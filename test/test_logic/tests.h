// Each test file runs its own tests; test_main.cpp calls them all. One program, so the panel's
// code is compiled once.
#pragma once

void run_parse_tests();
void run_requests_tests();
void run_poller_tests();
void run_poll_session_tests();
void run_status_tests();
void run_printers_tests();
void run_filament_tests();
void run_maintenance_tests();
void run_queue_tests();
void run_job_edit_tests();
void run_setup_tests();
void run_touch_tests();
void run_nfc_tests();
void run_navigator_tests();
