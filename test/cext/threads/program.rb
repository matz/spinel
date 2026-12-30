require_relative 'cxl_sample'
threads = Array.new(4) do |index|
  Thread.new do
    20.times do
      data = CxlData.new
      raise 'serialized result' unless CxlSample.serialized == 1
      raise 'native result' unless CxlSample.unlocked == 2
      value = CxlSample.reenter do |n|
        Thread.pass
        GC.start
        CxlSample.unlocked + n
      end
      raise 'reentry result' unless value == 3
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
puts total

reader, writer = IO.pipe
worker = Thread.new do
  CxlSample.unlocked
  writer.write("x")
  writer.flush
end
raise "descriptor wait timed out" unless CxlSample.wait_readable(reader.fileno)
worker.join
reader.close
writer.close
