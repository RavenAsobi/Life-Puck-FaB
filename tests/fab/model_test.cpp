#include "fab_model.h"
#include "fab_checkpoint.h"
#include "fab_catalog.h"
#include "fab_dice.h"
#include "fab_button.h"
#include "fab_records.h"
#include "fab_update.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
using namespace fab;
static uint32_t random_word = 0;
static uint32_t next_word() { return random_word++; }
int main() {
    {
        Model game, restored;
        game.toggle_timer();
        game.advance(12);
        LegacyState old{game.state(),snapshot_checksum(game.state())};
        StoredState legacy{old,0,0};
        uint32_t fraction=0;
        assert(restore_checkpoint(restored,legacy,0,fraction));
        assert(restored.state().elapsed==12 && !restored.state().timer_running);
        StoredState saved{old,43,800};
        game.advance(16);
        const auto clock=clock_checkpoint(43,game.state(),325);
        for (auto invalid : {clock_checkpoint(42,game.state(),325), (uint64_t(43)<<32)|100u,
                             (uint64_t(43)<<32)|4000000u}) {
            assert(restore_checkpoint(restored,saved,invalid,fraction));
            assert(restored.state().elapsed==12 && fraction==800);
        }
        assert(restore_checkpoint(restored,saved,clock,fraction));
        assert(restored.state().elapsed==28 && fraction==325 && !restored.state().timer_running);
        saved.base.state.life[0]=0;
        assert(!restore_checkpoint(restored,saved,clock,fraction));
    }
    ButtonGesture button;button.reset(false,0);
    assert(button.update(true,1)==ButtonGesture::None);
    assert(button.update(false,15)==ButtonGesture::None);
    assert(button.update(true,30)==ButtonGesture::None);
    assert(button.update(true,70)==ButtonGesture::Pressed);
    assert(button.update(false,170)==ButtonGesture::None);
    assert(button.update(false,210)==ButtonGesture::Short);
    assert(button.update(false,250)==ButtonGesture::None);
    assert(button.update(true,300)==ButtonGesture::None);
    assert(button.update(true,340)==ButtonGesture::Pressed);
    assert(button.update(true,1339)==ButtonGesture::None);
    assert(button.update(true,1340)==ButtonGesture::Long);
    assert(button.update(true,1500)==ButtonGesture::None);
    assert(button.update(false,1600)==ButtonGesture::None);
    assert(button.update(false,1640)==ButtonGesture::None); // Long-release must not start the clock.
    button.reset(true,0);button.update(true,3000);button.update(false,3010);
    assert(button.update(false,3050)==ButtonGesture::None); // Holding BOOT during reset is not a runtime action.
    int parsed;uint32_t asset_id;
    assert(parse_integer("999",0,999,parsed) && parsed==999);
    assert(!parse_integer("999999999999999999999",0,999,parsed));
    assert(!parse_integer("20oops",0,999,parsed) && !parse_integer(" 20",0,999,parsed));
    assert(valid_asset_id("8C789C09",asset_id) && !valid_asset_id("../../x",asset_id));
    assert(valid_record_name("match-00000001.csv") && !valid_record_name("../match-00000001.csv"));
    assert(csv_field("A,\"B\"")=="\"A,\"\"B\"\"\"");
    assert(csv_field("=1+2")=="\"'=1+2\"");
    uint8_t image_header[36]{};image_header[0]=0xe9;image_header[12]=9;
    image_header[32]=0x32;image_header[33]=0x54;image_header[34]=0xcd;image_header[35]=0xab;
    assert(valid_application_header(image_header,36));image_header[12]=0;
    assert(!valid_application_header(image_header,36));image_header[12]=9;image_header[32]=0;
    assert(!valid_application_header(image_header,36));
    BoardMarkerCheck marker;marker.feed(reinterpret_cast<const uint8_t *>(OTA_BOARD_MARKER),5);
    assert(!marker.valid());marker.feed(reinterpret_cast<const uint8_t *>(OTA_BOARD_MARKER+5),strlen(OTA_BOARD_MARKER)-5);assert(marker.valid());
    unsigned faces[6]{};
    for (unsigned i = 0; i < 600; ++i) ++faces[roll_d6(next_word) - 1];
    for (unsigned count : faces) assert(count == 100);
    random_word = UINT32_MAX - 3;
    assert(roll_d6(next_word) == 1 && random_word == 1); // Reject all four excess values, including UINT32_MAX.
    Model m;
    Snapshot record_before=m.state();m.change_life(0,-3);
    assert(record_legacy_history(m.state(),"Player 1","Player 2").find("\"imported_undo_history\"")!=std::string::npos);
    std::string csv=record_transition(record_before,m.state(),"touch","Player 1","Player 2");
    assert(csv.find("\"Player 1\",\"life\"")!=std::string::npos && csv.find("40,37")!=std::string::npos);
    record_before=m.state();m.undo();csv=record_transition(record_before,m.state(),"undo","Player 1","Player 2");
    assert(csv.find("\"undo\"")!=std::string::npos && csv.find("37,40")!=std::string::npos);
    assert(m.state().life[0] == 40 && m.remaining() == 55 * 60);
    m.start(Format::SilverAge, 20, 18, 35);
    assert(m.state().life[1] == 18 && m.remaining() == 35 * 60);
    assert(m.change_life(0, -3)); assert(m.state().life[0] == 17);
    assert(m.undo() && m.state().life[0] == 20);
    m.change_life(0, INT_MIN); assert(m.state().life[0] == 0);
    m.change_life(0, INT_MAX); assert(m.state().life[0] == 999);
    assert(!m.change_life(2, -1));
    m.change_counter(1, 0, 9); // Blood Debt belongs to P2, not P1.
    m.toggle_timer(); assert(!m.advance(15)); assert(m.state().elapsed == 15);
    unsigned before = m.remaining(); m.toggle_timer(); m.advance(100);
    assert(m.remaining() == before);
    Snapshot saved = m.state();
    Model restored; assert(restored.restore(saved));
    assert(!restored.state().timer_running && restored.state().counters[1][0] == 9);
    saved.history_head = HISTORY_SIZE; assert(!restored.restore(saved));
    saved = m.state(); saved.life[0] = -1; assert(!restored.restore(saved));
    saved = m.state(); saved.history[(saved.history_head + HISTORY_SIZE - 1) % HISTORY_SIZE].target = 900;
    assert(!restored.restore(saved));
    m.start(Format::CC, 40, 40, 1);
    m.change_life(0, -2);
    uint32_t id = token_catalog[0].id;
    int slot = m.use_token(id); assert(slot >= 0);
    assert(m.state().history_count == 1); // Token selection retains life history.
    assert(m.use_token(id) == slot);
    int second = m.use_token(id, true); assert(second != slot);
    m.change_token(slot, Domain::TokenQuantity, 3);
    m.change_token(second, Domain::TokenLife, -1);
    assert(m.state().tokens[slot].quantity == 4 && m.state().tokens[second].quantity == 1);
    m.change_token(slot, Domain::TokenTapped, 0);
    assert(m.state().tokens[slot].tapped && !m.state().tokens[second].tapped);
    assert(m.toggle_favorite(id) && m.is_favorite(id));
    m.remove_token(slot); // Undo must not target a reused group.
    assert(m.undo()); assert(m.state().tokens[second].life == atoi(token_catalog[0].health));
    assert(m.undo()); assert(m.state().life[0] == 40);
    assert(!m.undo());
    m.toggle_timer(); assert(m.advance(1000)); assert(!m.advance(1));
    assert(!m.state().timer_running && m.remaining() == 0);
    for (unsigned i = 0; i < HISTORY_SIZE + 17; ++i) m.change_life(i % 2, (i % 4 < 2) ? -1 : 1);
    assert(m.state().history_count == HISTORY_SIZE);
    unsigned undone = 0; while (m.undo()) ++undone;
    assert(undone == HISTORY_SIZE);
    m.start(Format::SilverAge, 20, 20, 35);
    assert(m.is_favorite(id) && m.state().counters[1][0] == 0 && m.state().tokens[second].id == 0);
    Snapshot sample = m.state(); uint32_t checksum = snapshot_checksum(sample);
    sample.life[0]--; assert(checksum != snapshot_checksum(sample));
    m.start(Format::CC, 40, 40, 55);
    m.change_life(0, -3); m.change_counter(0, 0, 7); m.change_life(1, -2);
    assert(m.undo_last(Domain::Life, 0));
    assert(m.state().life[0] == 40 && m.state().life[1] == 38 && m.state().counters[0][0] == 7);
    assert(m.undo() && m.state().life[1] == 40);
    assert(m.undo() && m.state().counters[0][0] == 0);
    assert(!m.undo());
    printf("FaB model tests passed (%u tokens, %u-byte snapshot).\n", (unsigned)token_catalog_size, (unsigned)sizeof(Snapshot));
}
