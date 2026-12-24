# A #close from another thread while a thread is inside a stdio call on the
# same File. The close released the FILE at once, so the thread went on with a
# freed one: with several workers, #gets waited for the lock of a FILE that no
# longer existed and the program hung. The FILE now stays until the call
# returns, and the next call raises IOError.
require "tmpdir"
Thread.report_on_exception = false

path = File.join(Dir.tmpdir, "io_close_during_stdio_call_#{Process.pid}")
text = "abcdefg hij\n" * 400

calls = {
  "gets" => ->(f) { f.gets },
  "gets limit" => ->(f) { f.gets(5) },
  "gets separator" => ->(f) { f.gets("hij") },
  "gets paragraph" => ->(f) { f.gets("") },
  "read" => ->(f) { f.read },
  "read length" => ->(f) { f.read(7) },
  "getc" => ->(f) { f.getc },
  "getbyte" => ->(f) { f.getbyte },
  "ungetbyte" => ->(f) { f.ungetbyte(65); f.getbyte },
  "eof?" => ->(f) { f.eof?; f.getbyte },
  "readlines" => ->(f) { f.readlines },
  "write" => ->(f) { f.write("abc") },
  "syswrite" => ->(f) { f.syswrite("abc") },
  "flush" => ->(f) { f.print("a"); f.flush },
  "fsync" => ->(f) { f.write("a"); f.fsync },
  "sync=" => ->(f) { f.sync = !f.sync },
  "pwrite" => ->(f) { f.pwrite("abc", 0) },
  "truncate" => ->(f) { f.truncate(3) },
  "fileno" => ->(f) { f.fileno },
  "tty?" => ->(f) { f.tty? },
  "dup" => ->(f) { f.dup.close },
}

calls.each do |name, call|
  ends = Hash.new(0)
  20.times do
    File.write(path, text)
    f = File.open(path, "r+")
    started = Queue.new
    threads = Array.new(3) do
      Thread.new do
        started << 1
        begin
          loop do
            16.times { call.(f) }
            Thread.pass
          end
        rescue IOError
          IOError
        rescue StandardError => e
          e.class
        end
      end
    end
    3.times { started.pop }
    f.close
    threads.each { |t| ends[t.value] += 1 }
  end
  puts "#{name}: #{ends}"
end
File.delete(path)
