require "tempfile"

Tempfile.open do |err|
  output = IO.popen(["sh", "-c", "printf output; printf error >&2"], in: File::NULL, err: err, &:read)
  err.rewind
  p [output, err.read, $?.success?]
end

class RedirectTarget
  attr_reader :calls

  def initialize(io)
    @io = io
    @calls = 0
  end

  def to_io
    @calls += 1
    @io
  end
end

Tempfile.open do |file|
  target = RedirectTarget.new(file.to_io)
  options = { [:out, :err] => target }.freeze
  p system("sh", "-c", "printf output; printf error >&2", options)
  file.rewind
  p [file.read, target.calls, options.values.first.equal?(target)]

  file.truncate(0)
  file.rewind
  target = RedirectTarget.new(file.to_io)
  pid = Process.spawn("sh", "-c", "printf extra >&3", 3 => target)
  Process.wait(pid)
  file.rewind
  p [file.read, target.calls, $?.success?]

  file.truncate(0)
  file.rewind
  pid = fork { exec("sh", "-c", "printf exec", out: RedirectTarget.new(file.to_io)) }
  Process.wait(pid)
  file.rewind
  p [file.read, $?.success?]
end

[nil, "file"].each do |value|
  begin
    Process.spawn("true", out: RedirectTarget.new(value))
  rescue ArgumentError, TypeError => error
    p error.class
  end
end

# system raises the error of to_io; it returns nil for a failed launch only
missing = Class.new { def to_io = File.open("/nonexistent/x") }.new
[[{ out: missing }], [{ out: missing, exception: false }], [{ 3 => missing }]].each do |options|
  begin
    p system("true", *options)
  rescue Errno::ENOENT => error
    p error.class
  end
end
p system("/nonexistent/command", out: RedirectTarget.new($stdout))

# a class or module with its own to_io is a target too
r, w = IO.pipe
class Target
  class << self
    attr_accessor :io
    def to_io = io
  end
end
module Mod; def self.to_io = Target.io; end
Target.io = w
p system("echo sys", out: Target)
Process.wait(spawn("echo spawn", out: Mod))
w.close
p r.read
begin; system("true", out: String); rescue => e; p e.class; end
