// How fast a processor is at this moment, for looking: with SASRT_PROCESSORSPEED=1 in the log. iOS makes it slower when the phone is
// warm or the battery is old, and the graphics chip takes some of the memory's time.
#pragma once

void StartProcessorSpeed();
// What was found since the last call.
void ReportProcessorSpeed();
