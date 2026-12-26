// Tests for the parts with no hardware in them. Run with: pio test -e test
//
// The JSON samples follow what Bambuddy 1.3 returns, trimmed, plus fields the panel must ignore.
#include <unity.h>
#include "tests.h"

int main()
{
  UNITY_BEGIN();
  run_parse_tests();
  run_requests_tests();
  run_poller_tests();
  run_poll_session_tests();
  run_status_tests();
  run_printers_tests();
  run_filament_tests();
  run_maintenance_tests();
  run_queue_tests();
  run_job_edit_tests();
  run_setup_tests();
  run_touch_tests();
  run_nfc_tests();
  run_navigator_tests();
  return UNITY_END();
}
