require "tmpdir"

# While a thread runs the file of an autoload, the constant is the file's for
# that thread. Another thread still has an autoload, and a read of it waits.
# A file of this test stops at gate("name") until the test lets it go.
$in = Hash.new { |h, k| h[k] = Thread::Queue.new }
$out = Hash.new { |h, k| h[k] = Thread::Queue.new }
$runs = Hash.new(0)
def gate(name)
  $in[name] << true
  $out[name].pop
end
def open_gate(name) = $out[name] << true
def asleep(thread)
  Thread.pass while thread.status == "run"
  thread
end
def t
  p yield
rescue Exception => e
  puts "#{e.class}: #{e.message.lines.first}"
end
def quiet(&block)
  Thread.new do
    Thread.current.report_on_exception = false
    block.call
  end
end
def view(name)
  path = Object.autoload?(name)
  [Object.const_defined?(name), Object.constants.include?(name), path && File.basename(path)]
end

Dir.mktmpdir do |dir|
  dir = File.realpath(dir)
  file = ->(name, body) { File.write("#{dir}/#{name}.rb", body) }
  auto = ->(const, name, body) do
    file.(name, "$runs[:#{name}] += 1\n#{body}")
    Object.autoload(const, "#{dir}/#{name}.rb")
  end

  auto.(:AwSeen, "aw_seen", <<~RUBY)
    p [defined?(AwSeen), view(:AwSeen)]
    gate(:before)
    class AwSeen
      A = 1
      p [defined?(AwSeen), view(:AwSeen), defined?(AwSeen::A), AwSeen::A, Object.const_get(:AwSeen).name]
      gate(:half)
      B = 2
    end
  RUBY
  p [defined?(AwSeen), view(:AwSeen)]
  a = Thread.new { AwSeen::B }
  $in[:before].pop
  p [defined?(AwSeen), view(:AwSeen)]
  b = asleep(Thread.new { defined?(AwSeen::A) })
  p b.status
  open_gate(:before)
  $in[:half].pop
  p [defined?(AwSeen), view(:AwSeen)]
  c = asleep(Thread.new { AwSeen::B })
  d = asleep(Thread.new { [AwSeen.name, AwSeen::B] })
  p [c.status, d.status]
  open_gate(:half)
  p a.value, b.value, c.value, d.value, view(:AwSeen), $runs[:aw_seen]

  # the file raises, after it defined the constant: the waiter runs it
  auto.(:AwRaise, "aw_raise", <<~RUBY)
    class AwRaise; end
    if $runs[:aw_raise] == 1
      gate(:aw_raise)
      raise "first"
    end
  RUBY
  a = quiet { AwRaise }
  $in[:aw_raise].pop
  b = asleep(Thread.new { AwRaise })
  open_gate(:aw_raise)
  t { a.value }
  p b.value, $runs[:aw_raise]

  # Thread#kill, Thread#raise and Thread#exit end the loading thread
  {
    AwKill: ->(th) { th.kill },
    AwInterrupt: ->(th) { th.raise(RuntimeError, "interrupt") },
    AwExit: ->(_) { open_gate(:AwExit) },
  }.each do |const, stop|
    name = const.to_s.downcase
    auto.(const, name, <<~RUBY)
      if $runs[:#{name}] == 1
        gate(:#{const})
        #{const == :AwExit ? "Thread.current.exit" : ""}
      end
      class #{const}; end
    RUBY
    a = quiet { Object.const_get(const); :not_stopped }
    $in[const].pop
    b = asleep(Thread.new { Object.const_get(const) })
    stop.(a)
    t { a.value }
    p b.value, $runs[name.to_sym]
  end

  # Thread#kill and Thread#raise end a waiting thread, and no other
  auto.(:AwWaiter, "aw_waiter", "gate(:aw_waiter)\nclass AwWaiter; end\n")
  a = Thread.new { AwWaiter }
  $in[:aw_waiter].pop
  b = asleep(Thread.new { AwWaiter; :not_stopped })
  c = asleep(quiet { AwWaiter; :not_stopped })
  d = asleep(Thread.new { AwWaiter })
  b.kill
  c.raise(RuntimeError, "interrupt")
  p b.value
  t { c.value }
  p d.status
  open_gate(:aw_waiter)
  p a.value, d.value, $runs[:aw_waiter]

  # the file reads its own constant before and after it defines it
  auto.(:AwSelf, "aw_self", "p defined?(AwSelf)\nt { AwSelf }\nclass AwSelf; end\np AwSelf\n")
  p AwSelf

  # another fiber of the loading thread sees a pending autoload
  auto.(:AwFiber, "aw_fiber", <<~RUBY)
    class AwFiber; X = 1; end
    Fiber.new { p defined?(AwFiber); t { AwFiber::X } }.resume
  RUBY
  p AwFiber::X

  # a file of the same name in another directory is not the autoload's: a read in it waits
  $LOAD_PATH.unshift(dir)
  %w[n two two/x two/x/one one].each { |d| Dir.mkdir("#{dir}/#{d}") }
  { AwError: ["aw_error", "n/aw_error"], AwErrors: ["one/aw_errors", "two/x/one/aw_errors"] }.each do |const, (own, other)|
    file.(own, "gate(:#{const})\nclass #{const}; end\n")
    file.(other, "p #{const}\n")
    Object.autoload(const, own)
    a = Thread.new { Object.const_get(const) }
    $in[const].pop
    b = quiet { require "#{dir}/#{other}" }
    Thread.pass until b.stop?
    open_gate(const)
    t { b.value }
    p a.value
  end

  # autoload again while the file runs: with the path the file still defines
  # the constant, and another path counts from the next read on
  auto.(:AwAgain, "aw_again", "gate(:aw_again)\nclass AwAgain; end\n")
  a = Thread.new { AwAgain }
  $in[:aw_again].pop
  Object.autoload(:AwAgain, "#{dir}/aw_again.rb")
  p Object.autoload?(:AwAgain)
  open_gate(:aw_again)
  p a.value, AwAgain, $runs[:aw_again]
  auto.(:AwNew, "aw_new", "gate(:aw_new)\nclass AwNew; X = 1; end\n")
  a = Thread.new { AwNew::X }
  $in[:aw_new].pop
  auto.(:AwNew, "aw_newer", "class AwNew; Y = 2; end\n")
  p File.basename(Object.autoload?(:AwNew)), AwNew::Y
  open_gate(:aw_new)
  p a.value, AwNew.constants.sort, $runs[:aw_new], $runs[:aw_newer]

  # a file that calls autoload for itself, in each spelling of its path, and
  # defines the constant only where it is not defined
  Dir.chdir(dir) do
    ["./aw_dot0.rb", "./aw_dot1", "aw_dot2", "aw_dot3.rb", "#{dir}/aw_dot4", "./one/../aw_dot5.rb"].each_with_index do |path, i|
      file.("aw_dot#{i}", "Object.autoload(:AwDot#{i}, #{path.dump})\np Object.autoload?(:AwDot#{i})\nAwDot#{i} = #{i} unless defined?(AwDot#{i})\n")
      Object.autoload(:"AwDot#{i}", i == 5 ? "./aw_dot5" : "#{dir}/aw_dot#{i}.rb")
      t { Object.const_get(:"AwDot#{i}") }
    end

    # the same where a require of the program passes the full path on
    module Kernel
      alias aw_require require
      def require(n) = aw_require($LOAD_PATH.map { File.join(_1.to_s, "#{n}.rb") }.find { File.file?(_1) } || n)
      private :require
    end
    file.("aw_over", "Object.autoload(:AwOver, './aw_over.rb')\np Object.autoload?(:AwOver)\nAwOver = 6 unless defined?(AwOver)\n")
    Object.autoload(:AwOver, "aw_over")
    t { AwOver }
  end
end
