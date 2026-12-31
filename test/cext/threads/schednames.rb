require_relative 'cxl_sample'
require 'monitor'

[Monitor.new, Mutex.new, Queue.new, SizedQueue.new(2)].each do |object|
  CxlSample.hold_class(object)
  GC.start
  GC.start
  300.times { |i| CxlSample.pass(1e300 + i * 1e290) }
  p CxlSample.saved_class
end
