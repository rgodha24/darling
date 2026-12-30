#import "XCTestPrivate.h"
#include <libproc.h>
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <sys/resource.h>

XCTPerformanceMetric const XCTPerformanceMetric_WallClockTime = @"com.apple.XCTPerformanceMetric_WallClockTime";

@implementation XCTPerformanceMeasurementTimestamp

@synthesize absoluteTime = _absoluteTime;
@synthesize date = _date;

- (instancetype)initWithAbsoluteTime:(uint64_t)absoluteTime date:(NSDate *)date
{
	self = [super init];
	if (self != nil)
	{
		_absoluteTime = absoluteTime;
		_date = [date copy];
	}
	return self;
}

- (instancetype)init { return [self initWithAbsoluteTime:mach_absolute_time() date:[NSDate date]]; }

- (uint64_t)absoluteTimeNanoSeconds
{
	mach_timebase_info_data_t timebase;
	mach_timebase_info(&timebase);
	return (uint64_t) ((__uint128_t) _absoluteTime * timebase.numer / timebase.denom);
}

- (id)copyWithZone:(NSZone *)zone { return self; }

@end

@implementation XCTPerformanceMeasurement

@synthesize identifier = _identifier;
@synthesize displayName = _displayName;
@synthesize doubleValue = _doubleValue;
@synthesize unitSymbol = _unitSymbol;

- (instancetype)initWithIdentifier:(NSString *)identifier displayName:(NSString *)displayName doubleValue:(double)doubleValue unitSymbol:(NSString *)unitSymbol
{
	self = [super init];
	if (self != nil)
	{
		_identifier = [identifier copy];
		_displayName = [displayName copy];
		_doubleValue = doubleValue;
		_unitSymbol = [unitSymbol copy];
	}
	return self;
}

@end

static NSArray<XCTPerformanceMeasurement *> *measurement(NSString *identifier, NSString *name, double value, NSString *unit)
{
	return @[ [[XCTPerformanceMeasurement alloc] initWithIdentifier:identifier displayName:name doubleValue:value unitSymbol:unit] ];
}

@implementation XCTClockMetric

- (instancetype)init { return [super init]; }
- (id)copyWithZone:(NSZone *)zone { return [[self class] new]; }

- (NSArray<XCTPerformanceMeasurement *> *)reportMeasurementsFromStartTime:(XCTPerformanceMeasurementTimestamp *)start toEndTime:(XCTPerformanceMeasurementTimestamp *)end error:(NSError **)error
{
	return measurement(@"com.apple.dt.XCTMetric_Clock.time.monotonic", @"Clock Monotonic Time",
		(end.absoluteTimeNanoSeconds - start.absoluteTimeNanoSeconds) / 1e9, @"s");
}

@end

@implementation XCTCPUMetric
{
	double _start;
	double _end;
}

static double processorTime(void)
{
	struct rusage usage;
	getrusage(RUSAGE_SELF, &usage);
	return usage.ru_utime.tv_sec + usage.ru_stime.tv_sec + (usage.ru_utime.tv_usec + usage.ru_stime.tv_usec) / 1e6;
}

- (instancetype)init { return [super init]; }
- (id)copyWithZone:(NSZone *)zone { return [[self class] new]; }
- (void)willBeginMeasuring { _start = processorTime(); }
- (void)didStopMeasuring { _end = processorTime(); }

- (NSArray<XCTPerformanceMeasurement *> *)reportMeasurementsFromStartTime:(XCTPerformanceMeasurementTimestamp *)start toEndTime:(XCTPerformanceMeasurementTimestamp *)end error:(NSError **)error
{
	return measurement(@"com.apple.dt.XCTMetric_CPU.time", @"CPU Time", _end - _start, @"s");
}

@end

@implementation XCTMemoryMetric
{
	double _start;
	double _end;
}

static double physicalMemory(void)
{
	task_vm_info_data_t info;
	mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
	if (task_info(mach_task_self(), TASK_VM_INFO, (task_info_t) &info, &count) != KERN_SUCCESS)
		return 0;
	return info.phys_footprint;
}

- (instancetype)init { return [super init]; }
- (id)copyWithZone:(NSZone *)zone { return [[self class] new]; }
- (void)willBeginMeasuring { _start = physicalMemory(); }
- (void)didStopMeasuring { _end = physicalMemory(); }

- (NSArray<XCTPerformanceMeasurement *> *)reportMeasurementsFromStartTime:(XCTPerformanceMeasurementTimestamp *)start toEndTime:(XCTPerformanceMeasurementTimestamp *)end error:(NSError **)error
{
	return measurement(@"com.apple.dt.XCTMetric_Memory.physical", @"Memory Physical", (_end - _start) / 1000, @"kB");
}

@end

@implementation XCTStorageMetric
{
	double _start;
	double _end;
}

static double writtenBytes(void)
{
	struct rusage_info_v2 info;
	if (proc_pid_rusage(getpid(), RUSAGE_INFO_V2, (rusage_info_t *) &info) != 0)
		return 0;
	return info.ri_diskio_byteswritten;
}

- (instancetype)init { return [super init]; }
- (id)copyWithZone:(NSZone *)zone { return [[self class] new]; }
- (void)willBeginMeasuring { _start = writtenBytes(); }
- (void)didStopMeasuring { _end = writtenBytes(); }

- (NSArray<XCTPerformanceMeasurement *> *)reportMeasurementsFromStartTime:(XCTPerformanceMeasurementTimestamp *)start toEndTime:(XCTPerformanceMeasurementTimestamp *)end error:(NSError **)error
{
	return measurement(@"com.apple.dt.XCTMetric_Storage.logicalWrites", @"Disk Logical Writes", (_end - _start) / 1000, @"kB");
}

@end

@implementation XCTMeasureOptions

@synthesize invocationOptions = _invocationOptions;
@synthesize iterationCount = _iterationCount;

+ (XCTMeasureOptions *)defaultOptions { return [self new]; }

- (instancetype)init
{
	self = [super init];
	if (self != nil)
		_iterationCount = 5;
	return self;
}

- (id)copyWithZone:(NSZone *)zone
{
	XCTMeasureOptions *copy = [[self class] new];
	copy.invocationOptions = _invocationOptions;
	copy.iterationCount = _iterationCount;
	return copy;
}

@end
