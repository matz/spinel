# The options of popen3, popen2 and popen2e: a trailing Hash is the options
# too, as CRuby takes it, and an option naming a stream the method pipes
# (out:, err:, in:) gives way to the pipe, so the pipes answered carry the
# child's streams whatever the caller said of them.
require "open3"

Open3.popen2("pwd", { chdir: "/" }) do |i, o, t|
  i.close
  p o.read.chomp
  t.join
end
Open3.popen3("sh", "-c", "echo out; echo err >&2", out: File::NULL, err: File::NULL) do |i, o, e, t|
  i.close
  p [o.read, e.read]
  t.join
end
# popen2e gives one pipe both streams: an option of either is the spawn's error, as in CRuby
[{ out: File::NULL }, { err: File::NULL }].each do |o|
  begin
    Open3.popen2e("sh", "-c", "echo both", o) { |i, oe, t| i.close; oe.read; t.join }
  rescue ArgumentError => e
    p [e.class, e.message]
  end
end
# its grouped key `[:out, :err]` is the pipe's, as CRuby sets it over a caller's
Open3.popen2e("sh", "-c", "echo both; echo e >&2", { [:out, :err] => File::NULL }) do |i, oe, t|
  i.close
  p oe.read.lines.sort
  t.join
end
Open3.popen2e("sh", "-c", "echo both", { chdir: "/" }) do |i, oe, t|
  i.close
  p oe.read
  t.join
end
Open3.popen2("cat", in: File::NULL) do |i, o, t|
  i.puts "through the pipe"
  i.close
  p o.read
  t.join
end
