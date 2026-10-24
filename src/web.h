// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Copyright (c) 2026 Steve Crozier
// Web interface: configuration, status and retrieval of stored prints. See
// web.cpp for the list of requests it answers.
#pragma once

namespace web {

void begin();  // registers the handlers and starts listening on port 80
void loop();   // call often from the Arduino loop()

}  // namespace web
