require_relative 'cxl_sample'
threads = Array.new(4) do |index|
  Thread.new do
    20.times do
      data = CxlData.new
      raise 'serialized result' unless CxlSample.serialized == 1
      raise 'native result' unless CxlSample.unlocked == 2
      result = CxlSample.callback do |n|
        Thread.pass
        GC.start
        CxlSample.serialized + n
      end
      raise 'callback result' unless result == 4
      message = "error-#{index}"
      caught = CxlSample.protected_callback do |step|
        raise message if step == 1
        Thread.pass
        GC.start
        0
      end
      raise 'cross-thread errinfo' unless caught == true
      GC.start
      raise 'TypedData result' unless data.touch == 1
    end
    20
  end
end
total = threads.map(&:value).sum
threads = nil
GC.start
raise 'TypedData callbacks did not run' unless CxlSample.gc_callbacks

m = CxlSample.new_mutex
raise if CxlSample.locked(m)
raise unless CxlSample.lock(m).equal?(m)
raise if CxlSample.try_lock(m)
begin
  CxlSample.lock(m)
  raise "recursive lock succeeded"
rescue ThreadError
end
begin
  CxlSample.nap(m, -1)
  raise "negative timeout accepted"
rescue ArgumentError
end
begin
  CxlSample.nap(m, "0")
  raise "string timeout accepted"
rescue TypeError
end
CxlSample.nap(m, 0)
raise unless CxlSample.locked(m)
raise unless CxlSample.unlock(m).equal?(m)
raise unless CxlSample.try_lock(m)
CxlSample.unlock(m)
begin
  CxlSample.synchronize(m) { raise "in block" }
rescue RuntimeError => e
  raise unless e.message == "in block"
else
  raise "block exception was swallowed"
end
raise if CxlSample.locked(m)
CxlSample.lock(m)
ready = Queue.new
worker = Thread.new do
  ready << true
  CxlSample.synchronize(m) { |held| held.equal?(m) }
end
ready.pop
2000.times do
  break if worker.status == "sleep"
  sleep 0.001
end
raise "worker did not block" unless worker.status == "sleep"
CxlSample.unlock(m)
raise unless worker.value
raise if CxlSample.locked(m)

puts total
