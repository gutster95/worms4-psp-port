"""The CPU's counters of three seconds (runtime/samp): counters.py file"""
import struct, sys
N = 'enable systemck cpuck internal memory copz vfpu sleep bus_access uncached_load uncached_store cached_load cached_store i_miss d_miss d_writeback cop0 fpu vfpu_inst local_bus'.split()
v = dict(zip(N, struct.unpack('<20I', open(sys.argv[1], 'rb').read(80)))); c = max(1, v['cpuck'])
print('CPU %.1f million cycles a second' % (c / 3e6)); print('  '.join('%s %.1f%%' % (k, 100 * v[k] / c) for k in ('internal', 'memory', 'copz', 'vfpu', 'sleep')))
print('per 1000 cycles: ' + '  '.join('%s %.2f' % (k, 1000 * v[k] / c) for k in N[8:]))
