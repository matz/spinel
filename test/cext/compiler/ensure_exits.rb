require_relative "ensure_exits"
class Exit
  attr_reader :log
  def initialize(kind, after = nil)
    @kind = kind
    @after = after
    @log = []
  end
  def go
    case @kind
    when :throw then throw(:out, "thrown #{@log.size}")
    when :raise then raise(ArgumentError, "raised")
    when :handled
      begin
        raise "first"
      rescue
        throw(:out, "thrown")
      end
    else @kind
    end
  end
  def cleanup
    GC.start
    @log << [:cleanup, $!.class]
    after = @after
    @after = nil
    case after
    when :throw then throw(:out, "cleanup")
    when :raise then raise(IOError, "cleanup")
    when :own then @log << catch(:out) { throw(:out, "own") }
    end
  end
  def protected(state) = @log << [:state, state]
end
def report(name)
  value = begin
    yield
  rescue StandardError => error
    [error.class, error.message]
  end
  p [name, value, $!]
end
def returns(name, exit)
  EnsureExits.public_send(name, exit) { |x| return [:returned, x] }
  :passed
end
%i[ensured nested rescue protected].each do |name|
  [:throw, :raise, :handled, 5].product([nil, :throw, :raise, :own]).each do |kind, after|
    exit = Exit.new(kind, after)
    report([name, kind, after]) { catch(:out) { [EnsureExits.public_send(name, exit)] } }
    p exit.log
  end
end
%i[ensured_yield nested protected].each do |name|
  [nil, :throw, :raise, :own].each do |after|
    exits = Array.new(4) { Exit.new(nil, after) }
    report([name, :break, after]) { catch(:out) { [EnsureExits.public_send(name, exits[0]) { |x| break "broke #{x}" }] } }
    report([name, :return, after]) { catch(:out) { returns(name, exits[1]) } }
    report([name, :throw, after]) { catch(:out) { EnsureExits.public_send(name, exits[2]) { |x| throw :out, "thrown #{x}" } } }
    report([name, :next, after]) { catch(:out) { EnsureExits.public_send(name, exits[3]) { |x| next x + 1 } } }
    p exits.map(&:log)
  end
end
p EnsureExits.stopped(Exit.new(:raise)), EnsureExits.stopped(Exit.new(5))
p catch(:out) { [EnsureExits.stopped(Exit.new(:throw))] }
p [EnsureExits.stopped(Exit.new(nil)) { break 3 }]
# a thread that ends or is raised in while the body waits
%i[ensured_yield nested protected].each do |name|
  %i[kill raise].each do |way|
    exit = Exit.new(nil)
    waiting = Queue.new
    thread = Thread.new do
      EnsureExits.public_send(name, exit) { waiting << 1; sleep }
    rescue RuntimeError => error
      error.message
    end
    waiting.pop
    Thread.pass until thread.stop?
    way == :kill ? thread.kill : thread.raise("stop")
    p [name, way, thread.value, exit.log.count { |entry| entry[0] == :cleanup }]
  end
end
# each exit leaves the extension's lock free for another thread
p 4.times.map { |i|
  Thread.new { 50.times.sum { catch(:out) { EnsureExits.nested(Exit.new(:throw)) }.size + returns(:nested, Exit.new(nil)).size } }
}.sum(&:value)
# a top-level proc's return, stopped and then passed on, which ends the script
script = proc { return }
p EnsureExits.stopped(Exit.new(nil), &script)
last = Exit.new(nil)
at_exit { p last.log }
begin
  EnsureExits.protected(last, &script)
ensure
  p :ensure
end
p :not_reached
