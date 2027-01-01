require "tmpdir"

Dir.mktmpdir do |dir|
  $entered = Queue.new
  $leave = [Queue.new, Queue.new]
  paths = 2.times.map do |i|
    path = "#{dir}/part#{i}.rb"
    File.write(path, "$entered << #{i}\n$leave[#{i}].pop\nGC.start\n")
    path
  end
  threads = paths.map do |path|
    thread = Thread.new { require path }
    p $entered.pop
    thread
  end
  GC.start
  $leave[0] << true
  p threads.first.value
  GC.start
  $leave[1] << true
  p threads.last.value
  p paths.map { |path| require path }

  failed = "#{dir}/failed.rb"
  File.write(failed, "GC.start\nraise 'retry'\n")
  begin
    require failed
  rescue RuntimeError => e
    p e.message
  end
  GC.start
  File.write(failed, "GC.start\n")
  p require(failed), require(failed)
end
