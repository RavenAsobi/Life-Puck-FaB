#if defined(BOARD_1_85B) && !defined(FAB_HOST_TEST)
#include "fab_storage.h"
#include "fab_platform.h"
#include "fab_records.h"
#include "config.h"
#include <LittleFS.h>
#include <Preferences.h>
#include <algorithm>
#include <vector>
namespace fab {
namespace {
bool ready=false, limited=false, failed=false, initialized=false;
String current, pending;
uint32_t last_flush=0;
size_t space_budget=0;
bool space_known=false;
bool has_room(size_t bytes) {
    if (bytes>16384) return false;
    if (!space_known || space_budget < bytes) {
        size_t total=LittleFS.totalBytes(), used=LittleFS.usedBytes();
        // Refresh periodically by bytes written, reserving space for metadata.
        if (!total || used>total || total-used<32768+bytes) return false;
        space_budget=std::min<size_t>(16384,total-used-32768);
        space_known=true;
    }
    space_budget-=bytes;
    return true;
}
size_t written=0;
void prune() {
    std::vector<String> files;
    File dir=LittleFS.open("/records");
    if(!dir || !dir.isDirectory())return;
    for(File file=dir.openNextFile();file;file=dir.openNextFile()) {
        String name=file.name();if(valid_record_name(name.c_str()))files.push_back(name);
    }
    std::sort(files.begin(),files.end());
    while(files.size()>FAB_RECORD_LIMIT) {LittleFS.remove("/records/"+files.front());files.erase(files.begin());}
}
bool new_record() {
    if(!storage_flush())return false;
    Preferences settings;if(!settings.begin("fabweb",false))return false;
    unsigned sequence=settings.getUInt("record_seq",0)+1;
    if(sequence>99999999) {settings.end();return false;}
    char name[24];String candidate;
    do {
        if(sequence>99999999) {settings.end();return false;}
        snprintf(name,sizeof(name),"match-%08u.csv",sequence);
        candidate="/records/"+String(name);
        if(!LittleFS.exists(candidate))break;
        ++sequence;
    } while(true);
    File file=LittleFS.open(candidate,FILE_WRITE);
    if(!file) {settings.end();return false;}
    std::string header=record_header();
    bool ok=file.write(reinterpret_cast<const uint8_t *>(header.data()),header.size())==header.size();file.close();
    if(ok)ok=settings.putUInt("record_seq",sequence)==sizeof(uint32_t);
    if(ok) {space_known=false;settings.putBool("record_full",false);current=candidate;written=header.size();limited=false;failed=false;prune();}
    settings.end();return ok;
}
}
void storage_init(const Model &model) {
    if(initialized)return;
    initialized=true;
    // Never auto-format: an old filesystem may contain records or user assets.
    ready=LittleFS.begin(false,"/littlefs",6,"spiffs");
    if(!ready) {failed=true;printf("[fab] LittleFS missing; install the artwork filesystem\n");return;}
    if(!LittleFS.exists("/records") && !LittleFS.mkdir("/records")) {ready=false;failed=true;return;}
    Preferences settings;unsigned sequence=0;bool record_full=false;
    if(settings.begin("fabweb",true)) {sequence=settings.getUInt("record_seq",0);record_full=settings.getBool("record_full",false);settings.end();}
    char path[40];snprintf(path,sizeof(path),"/records/match-%08u.csv",sequence);
    if(sequence && LittleFS.exists(path)) {current=path;File file=LittleFS.open(current);written=file.size();limited=record_full || written>=FAB_RECORD_MAX_BYTES-256;}
    else {
        if(!new_record()) {failed=true;return;}
        pending+=record_legacy_history(model.state(),platform_player_name(0),platform_player_name(1)).c_str();
    }
    storage_record(model.state(),model.state(),"resume");
}
bool storage_ready() {return ready;}
bool storage_begin_match() {
    // Refuse to append a new game to the previous file after a rotation error.
    if (!ready) return true; // Offline play remains possible without a filesystem.
    if (new_record()) return true;
    failed=true;
    return false;
}
void storage_record(const Snapshot &before,const Snapshot &after,const char *action) {
    if(!ready || !current.length() || limited)return;
    std::string text=record_transition(before,after,action,platform_player_name(0),platform_player_name(1));
    if(text.empty())return;
    if(pending.length()+text.size()>16384 || written+pending.length()+text.size()>FAB_RECORD_MAX_BYTES-256 || !has_room(text.size())) {
        pending+="0,\"record_limit\",\"\",\"Export is truncated; undo history remains available\",00000000,\"\",0,0\r\n";
        limited=true;
        Preferences settings;if(settings.begin("fabweb",false)) {settings.putBool("record_full",true);settings.end();}
        storage_flush();return;
    }
    if (!pending.concat(text.c_str(),text.size())) { failed=true; limited=true; }
}
void storage_loop(uint32_t now) {
    const unsigned interval = !failed && pending.length()>=2048 ? 100 : 1000;
    if (pending.length() && uint32_t(now-last_flush)>=interval) {
        storage_flush();
        last_flush=now;
    }
}
bool storage_flush() {
    if(!pending.length())return true;
    if(!ready || !current.length())return false;
    File file=LittleFS.open(current,FILE_APPEND);
    if(!file) {space_known=false;failed=true;return false;}
    // A buffered write can report success before LittleFS actually commits.
    // Check the size on the next open too, so retries never duplicate a prefix.
    size_t end=file.size();
    if (end<written || end-written>pending.length()) {failed=true;return false;}
    const size_t skip=end-written;
    if (skip<pending.length()) {
        file.write(reinterpret_cast<const uint8_t *>(pending.c_str())+skip,pending.length()-skip);
        file.flush();
    }
    file.close();
    File check=LittleFS.open(current,FILE_READ);
    end=check ? check.size() : 0;
    if (end<written || end-written>pending.length()) {failed=true;return false;}
    size_t bytes=end-written;
    written+=bytes;
    pending.remove(0,bytes);
    failed=pending.length()!=0;
    if (failed) space_known=false;
    return !failed;
}
const char *storage_current_record() {const char *name=strrchr(current.c_str(),'/');return name?name+1:"";}
bool storage_record_limited() {return limited;}
bool storage_record_error() {return failed;}
}
#endif
