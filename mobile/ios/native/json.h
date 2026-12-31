// What NSJSONSerialization read, of which nothing is sure: a value of the wrong kind is as one that isn't there.
#pragma once
#include "foundation.h"
#include <string>

template<class Kind> Kind* As(id value)
{
	return [value isKindOfClass:[Kind class]] ? value : nil;
}

inline std::string Text(id value)
{
	return As<NSString>(value).UTF8String ?: "";
}
