#if defined(BOARD_1_85B) && !defined(FAB_HOST_TEST)
#include "fab_wireless.h"
#include "fab_app.h"
#include "fab_assets.h"
#include "fab_catalog.h"
#include "fab_platform.h"
#include "fab_records.h"
#include "fab_storage.h"
#include "fab_update.h"
#include "fab_web_page.h"
#include "config.h"
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <algorithm>
#include <vector>
namespace fab {
namespace {
WebServer server(80);
bool active=false,initialized=false,updating=false,upload_ok=false;
String ssid,password,session,upload_error;
uint32_t no_client_since=0,restart_at=0;
unsigned artwork_count=0;
uint8_t upload_header[36]{};size_t header_bytes=0,uploaded=0;
BoardMarkerCheck marker;
String quote(const char *value) {
    String result="\"";
    for(const uint8_t *p=reinterpret_cast<const uint8_t *>(value);p && *p;++p) {
        if(*p=='"' || *p=='\\')result+='\\';
        if(*p<32) {char code[7];snprintf(code,sizeof(code),"\\u%04x",*p);result+=code;}
        else result+=static_cast<char>(*p);
    }
    return result+'"';
}
String hex_id(uint32_t id) {char value[9];snprintf(value,sizeof(value),"%08lX",(unsigned long)id);return value;}
void send_json(int status,const String &body) {server.sendHeader("Cache-Control","no-store");server.sendHeader("X-Content-Type-Options","nosniff");server.send(status,"application/json",body);}
void error(int status,const char *message) {send_json(status,"{\"error\":"+quote(message)+"}");}
bool authorized() {
    String origin=server.header("Origin");
    return active && server.header("X-Puck-Token")==session && (!origin.length() || origin=="http://192.168.4.1");
}
bool mutate() {if(!authorized()) {error(403,"Reconnect to the puck and reload this page.");return false;}platform_activity();return true;}
bool integer(const char *key,int low,int high,int &value) {return server.hasArg(key) && parse_integer(server.arg(key).c_str(),low,high,value);}
bool asset(uint32_t &id) {return valid_asset_id(server.arg("id").c_str(),id);}
void ok(bool success,const char *message="Operation unavailable or token table is full.") {if(success)send_json(200,"{\"ok\":true}");else error(409,message);}
void state_json() {
    const auto &s=app_model().state();
    String result;result.reserve(2700);
    result="{\"version\":"+quote(wireless_version())+",\"board\":"+quote(OTA_BOARD_MARKER)+",\"session\":"+quote(session.c_str());
    result+=",\"names\":["+quote(platform_player_name(0))+","+quote(platform_player_name(1))+"]";
    result+=",\"format\":"+String(static_cast<unsigned>(s.format))+",\"initial\":["+String(s.initial[0])+","+String(s.initial[1])+"]";
    result+=",\"life\":["+String(s.life[0])+","+String(s.life[1])+"]";
    result+=",\"duration\":"+String(s.duration)+",\"elapsed\":"+String(s.elapsed)+",\"remaining\":"+String(app_model().remaining());
    result+=",\"running\":"+String(s.timer_running?"true":"false")+",\"brightness\":"+String(platform_brightness());
    result+=",\"sound\":"+String(platform_sound()?"true":"false")+",\"dim\":"+String(platform_dim_seconds())+",\"sleep\":"+String(platform_sleep_seconds());
    result+=",\"storage\":"+String(storage_ready()?"true":"false")+",\"artwork_count\":"+String(artwork_count);
    result+=",\"record_limited\":"+String(storage_record_limited()?"true":"false")+",\"record_error\":"+String(storage_record_error()?"true":"false");
    result+=",\"favorites\":[";bool first=true;for(uint32_t id:s.favorites)if(id) {if(!first)result+=',';result+=quote(hex_id(id).c_str());first=false;}result+="]";
    result+=",\"tokens\":[";first=true;
    for(unsigned i=0;i<TOKEN_SLOTS;++i)if(s.tokens[i].id) {
        const auto &t=s.tokens[i];if(!first)result+=',';first=false;
        result+="{\"slot\":"+String(i)+",\"id\":"+quote(hex_id(t.id).c_str())+",\"quantity\":"+String(t.quantity)+",\"life\":"+String(t.life)+",\"tapped\":"+String(t.tapped?"true":"false")+"}";
    }
    result+="]}";send_json(200,result);
}
void catalog_json() {
    String result;result.reserve(10000);result="{\"tokens\":[";
    for(size_t i=0;i<token_catalog_size;++i) {
        const auto &t=token_catalog[i];if(i)result+=',';
        result+="{\"id\":"+quote(hex_id(t.id).c_str())+",\"name\":"+quote(t.name)+",\"type\":"+quote(t.type)+",\"power\":"+quote(t.power)+",\"defense\":"+quote(t.defense)+",\"health\":"+quote(t.health)+"}";
    }
    result+="]}";send_json(200,result);
}
void settings_post() {
    if(!mutate())return;
    int brightness,sound,dim,sleep;
    if(!integer("brightness",10,100,brightness) || !integer("sound",0,1,sound) || !integer("dim",0,120,dim) || !integer("sleep",0,600,sleep) ||
       !(dim==0 || dim==30 || dim==60 || dim==120) || !(sleep==0 || sleep==120 || sleep==300 || sleep==600)) {error(400,"Invalid brightness, sound or power setting.");return;}
    if(!platform_player_names(server.arg("me").c_str(),server.arg("you").c_str())) {error(400,"Names require 1-24 printable English characters; settings could not be saved.");return;}
    platform_brightness(brightness);platform_sound(sound);platform_dim_seconds(dim);platform_sleep_seconds(sleep);app_settings_changed();ok(true);
}
void display_post() {
    if(!mutate())return;
    String input=server.arg("ids");uint32_t ids[4]{};unsigned count=0;int begin=0;
    if(!input.length() || input.length()>35) {error(400,"Select one to four different tokens.");return;}
    while(begin<static_cast<int>(input.length())) {
        int end=input.indexOf(',',begin);if(end<0)end=input.length();
        if(count>=4 || !valid_asset_id(input.substring(begin,end).c_str(),ids[count])) {error(400,"Invalid token selection.");return;}
        for(unsigned i=0;i<count;++i)if(ids[i]==ids[count]) {error(400,"Choose different token types.");return;}
        ++count;begin=end+1;
    }
    if(input.endsWith(",")) {error(400,"Invalid token selection.");return;}
    ok(app_show_tokens(ids,count), "Token display is unavailable in the current mode.");
}
void records_json() {
    if (!storage_flush()) {error(503,"Record write failed. Retry shortly.");return;}
    String result="{\"files\":[";std::vector<String> names;
    if(storage_ready()) {
        File dir=LittleFS.open("/records");
        for(File file=dir.openNextFile();file;file=dir.openNextFile()) {String name=file.name();if(valid_record_name(name.c_str()))names.push_back(name);}
    }
    std::sort(names.begin(),names.end(),[](const String &a,const String &b){return a>b;});
    bool first=true;for(const auto &name:names) {
        File file=LittleFS.open("/records/"+name);if(!file)continue;
        if(!first)result+=',';first=false;
        result+="{\"name\":"+quote(name.c_str())+",\"bytes\":"+String(file.size())+",\"current\":"+String(name==storage_current_record()?"true":"false")+"}";
    }
    result+="]}";send_json(200,result);
}
void export_record() {
    if(!authorized()) {error(403,"Reload the phone manager before downloading records.");return;}
    String name=server.arg("file");
    if (name=="judge.csv") {
        server.sendHeader("Content-Disposition","attachment; filename=judge.csv");
        server.sendHeader("Cache-Control","no-store");
        server.send(200,"text/csv; charset=utf-8",judge_csv().c_str());
        return;
    }
    if(!valid_record_name(name.c_str())) {error(400,"Invalid record filename.");return;}
    if (!storage_flush()) {error(503,"Record write failed. Retry shortly.");return;}
    File file=LittleFS.open("/records/"+name,FILE_READ);
    if(!file) {error(404,"Record not found.");return;}
    server.sendHeader("Content-Disposition","attachment; filename=\""+name+"\"");
    server.sendHeader("Cache-Control","no-store");server.streamFile(file,"text/csv; charset=utf-8");file.close();
}
void abort_upload(const char *message) {upload_error=message;Update.abort();updating=false;}
void firmware_upload() {
    HTTPUpload &upload=server.upload();
    if(upload.status==UPLOAD_FILE_START) {
        upload_ok=false;upload_error="";uploaded=header_bytes=0;marker.reset();
        if(!authorized()) {upload_error="Reconnect and reload the phone manager.";return;}
        if(app_judge_timing()) {upload_error="Finish judge timing before updating.";return;}
        if(app_model().state().timer_running) {upload_error="Pause the match timer on your puck before updating.";return;}
        if(!upload.filename.endsWith(".bin")) {upload_error="Choose the application firmware.bin file.";return;}
        if(!app_flush() || !storage_flush()) {upload_error="Match save failed; update cancelled.";return;}
        updating=true;platform_activity();
        if(!Update.begin(UPDATE_SIZE_UNKNOWN,U_FLASH))abort_upload("Could not open the inactive firmware partition.");
    } else if(upload.status==UPLOAD_FILE_WRITE) {
        if(!updating || upload_error.length())return;
        if(uploaded+upload.currentSize>0x500000) {abort_upload("Firmware exceeds the 5 MB application partition.");return;}
        uploaded+=upload.currentSize;marker.feed(upload.buf,upload.currentSize);
        size_t consumed=0;
        if(header_bytes<sizeof(upload_header)) {
            size_t take=sizeof(upload_header)-header_bytes;if(take>upload.currentSize)take=upload.currentSize;
            memcpy(upload_header+header_bytes,upload.buf,take);header_bytes+=take;consumed=take;
            if(header_bytes<sizeof(upload_header))return;
            if(!valid_application_header(upload_header,sizeof(upload_header))) {abort_upload("Use an ESP32-S3 1.85B application image, not a factory image.");return;}
            if(Update.write(upload_header,sizeof(upload_header))!=sizeof(upload_header)) {abort_upload("Firmware write failed.");return;}
        }
        if(upload.currentSize>consumed && Update.write(upload.buf+consumed,upload.currentSize-consumed)!=upload.currentSize-consumed) {abort_upload("Firmware write failed.");return;}
        platform_activity();
    } else if(upload.status==UPLOAD_FILE_END) {
        if(!updating || upload_error.length())return;
        if(!marker.valid() || header_bytes!=sizeof(upload_header)) {abort_upload("The firmware is not marked for FAB PUCK 1.85B.");return;}
        upload_ok=Update.end(true);updating=false;
        if(!upload_ok)upload_error="Image verification failed. The previous application is retained.";
    } else if(upload.status==UPLOAD_FILE_ABORTED)abort_upload("Upload interrupted. The previous application is retained.");
}
void routes() {
    const char *headers[]={"X-Puck-Token","Origin"};server.collectHeaders(headers,2);
    server.on("/",HTTP_GET,[](){server.sendHeader("Content-Encoding","gzip");server.sendHeader("Cache-Control","no-store");server.sendHeader("X-Content-Type-Options","nosniff");server.send_P(200,"text/html; charset=utf-8",reinterpret_cast<const char *>(fab_web_gzip),sizeof(fab_web_gzip));});
    server.on("/api/state",HTTP_GET,state_json);
    server.on("/api/catalog",HTTP_GET,catalog_json);
    server.on("/api/settings",HTTP_POST,settings_post);
    server.on("/api/favorite",HTTP_POST,[](){if(!mutate())return;uint32_t id;if(!asset(id)){error(400,"Unknown token.");return;}ok(app_favorite(id),"Favorites are full (8 max), or the device is busy.");});
    server.on("/api/preview",HTTP_POST,[](){if(!mutate())return;uint32_t id;if(!asset(id)){error(400,"Unknown token.");return;}ok(app_preview_token(id),"Token preview is unavailable in the current mode.");});
    server.on("/api/push",HTTP_POST,[](){
        if(!mutate())return;
        uint32_t id;if(!asset(id)){error(400,"Unknown token.");return;}
        if (server.hasArg("existing")) ok(app_push_token(id,true)>=0,"This token is no longer on the table.");
        else ok(app_push_token(id)>=0);
    });
    server.on("/api/display",HTTP_POST,display_post);
    server.on("/api/token",HTTP_POST,[](){
        if(!mutate())return;int slot,delta;String field=server.arg("field");
        if(!integer("slot",0,TOKEN_SLOTS-1,slot) || !integer("delta",-999,999,delta) || (field!="quantity" && field!="life" && field!="tapped")) {error(400,"Invalid token change.");return;}
        uint32_t expected;if(!asset(expected) || app_model().state().tokens[slot].id!=expected) {error(409,"Token group changed. Refresh the Table page.");return;}
        ok(app_change_token(slot,field=="quantity"?Domain::TokenQuantity:field=="life"?Domain::TokenLife:Domain::TokenTapped,delta));
    });
    server.on("/api/remove",HTTP_POST,[](){if(!mutate())return;int slot;if(!integer("slot",0,TOKEN_SLOTS-1,slot)){error(400,"Invalid token group.");return;}uint32_t expected;if(!asset(expected) || app_model().state().tokens[slot].id!=expected){error(409,"Token group changed. Refresh the Table page.");return;}ok(app_remove_token(slot));});
    server.on("/api/new-match",HTTP_POST,[](){
        if(!mutate())return;int format,me,you,minutes;
        if(!integer("format",0,2,format)||!integer("me",1,999,me)||!integer("you",1,999,you)||!integer("minutes",1,180,minutes)){error(400,"Invalid starting life or duration.");return;}
        ok(app_new_game(static_cast<Format>(format),me,you,minutes),"Check match and storage status on the puck.");
    });
    server.on("/api/records",HTTP_GET,records_json);
    server.on("/api/export",HTTP_GET,export_record);
    server.on("/api/update",HTTP_POST,[](){
        if(upload_ok) {send_json(200,"{\"ok\":true,\"restart\":true}");restart_at=millis()+800;}
        else error(400,upload_error.length()?upload_error.c_str():"No valid firmware was uploaded.");
    },firmware_upload);
    server.onNotFound([](){
        String uri=server.uri();
        if(server.method()==HTTP_GET && uri.startsWith("/art/") && uri.endsWith(".jpg") && uri.length()==17) {
            uint32_t id;if(valid_asset_id(uri.substring(5,13).c_str(),id)) {
                char path[36];
                unsigned variant = art_variant(id);
                art_path(path, sizeof(path), id, variant);
                File file = LittleFS.open(path, FILE_READ);
                if (!file && variant) {
                    art_path(path, sizeof(path), id, 0);
                    file = LittleFS.open(path, FILE_READ);
                }
                if (file) {
                    server.sendHeader("Cache-Control", art_variants(id) > 1 ? "no-store" : "public, max-age=86400");
                    server.streamFile(file, "image/jpeg");
                    file.close();
                    return;
                }
                server.sendHeader("Cache-Control","no-store");
                server.send(200, "image/svg+xml",
                    R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 48 48"><path fill="#213534" d="M0 0h48v48H0z"/><circle cx="24" cy="24" r="14" fill="none" stroke="#3b6563" stroke-width="2"/><path fill="#72a7af" d="m24 17 7 7-7 7-7-7z"/></svg>)");
                return;
            }
        }
        error(404,"Not found.");
    });
}
}
void wireless_init() {
    if(initialized)return;initialized=true;
    uint64_t mac=ESP.getEfuseMac();char tail[7];snprintf(tail,sizeof(tail),"%06lX",(unsigned long)((mac>>24)&0xFFFFFF));ssid=String(FAB_WIFI_PREFIX)+tail;
    Preferences settings;if(settings.begin("fabweb",false)) {password=settings.getString("wifi_pass","");
        if(password.length()!=12) {const char alphabet[]="23456789ABCDEFGHJKLMNPQRSTUVWXYZ";password="";for(unsigned i=0;i<12;++i)password+=alphabet[platform_random()%(sizeof(alphabet)-1)];settings.putString("wifi_pass",password);}settings.end();}
    if(password.length()!=12) {password="";const char alphabet[]="23456789ABCDEFGHJKLMNPQRSTUVWXYZ";for(unsigned i=0;i<12;++i)password+=alphabet[platform_random()%(sizeof(alphabet)-1)];}
    if(storage_ready())for(size_t i=0;i<token_catalog_size;++i)if(LittleFS.exists("/tokens/"+hex_id(token_catalog[i].id)+".jpg"))++artwork_count;
    routes();
}
bool wireless_start() {
    wireless_init();if(active)return true;
    session="";for(unsigned i=0;i<4;++i)session+=hex_id(platform_random());
    active=true; // SAR entropy must be off before enabling the RF subsystem.
    WiFi.mode(WIFI_AP);WiFi.softAPConfig(IPAddress(192,168,4,1),IPAddress(192,168,4,1),IPAddress(255,255,255,0));
    if(!WiFi.softAP(ssid.c_str(),password.c_str(),1,false,2)) {WiFi.mode(WIFI_OFF);active=false;return false;}
    server.begin();no_client_since=millis();return true;
}
void wireless_stop() {if(updating)return;server.stop();WiFi.softAPdisconnect(true);WiFi.mode(WIFI_OFF);active=false;session="";}
void wireless_loop(uint32_t now) {
    if(!active)return;server.handleClient();
    if(restart_at && static_cast<int32_t>(millis()-restart_at)>=0) {storage_flush();ESP.restart();}
    if(WiFi.softAPgetStationNum())no_client_since=now;
    else if(!updating && uint32_t(now-no_client_since)>600000) {wireless_stop();app_refresh();}
}
bool wireless_active(){return active;}
bool wireless_updating(){return updating;}
const char *wireless_ssid(){return ssid.c_str();}
const char *wireless_password(){return password.c_str();}
unsigned wireless_clients(){return active?WiFi.softAPgetStationNum():0;}
const char *wireless_version(){return "2.1.0";}
}
#endif
