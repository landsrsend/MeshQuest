#pragma once
#include "sensors/LocationProvider.h"
class SensorManager { public: LocationProvider* loc = nullptr; virtual LocationProvider* getLocationProvider() { return loc; } virtual ~SensorManager() {} };
