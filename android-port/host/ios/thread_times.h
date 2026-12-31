// How busy each thread keeps a processor, for looking: with SASRT_THREADTIMES=1 in the log. An iPhone with an A10 has two cores
// for all of them together.
#pragma once

// Those since the last call. seconds: how long ago that was.
void ReportThreadTimes(double seconds);
