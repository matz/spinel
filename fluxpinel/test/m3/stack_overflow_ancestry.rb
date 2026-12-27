# A hook that includes its own module again runs the stack out inside the
# change of the ancestors, and so does a copy or an include at the end of
# the stack. The SystemStackError leaves no lock held, so the
# classes answer after it. Each case is a process of its own, which the
# deadline ends when it hangs; k more frames below the recursion end the
# stack at another place of it.
require "rbconfig"

PROGRAM = <<~'RUBY'
  module Again
    def self.included(base) = base.include(Again)
    def self.extended(base) = base.extend(Again)
    def self.prepended(base) = base.prepend(Again)
  end
  class Ours < StandardError; end
  def below(k, &block) = k == 0 ? yield : below(k - 1, &block)
  def deep(add, k)
    below(k) { Class.new.send(add, Again) }
  rescue SystemStackError
    begin
      raise Ours
    rescue Ours => e
      e.class.ancestors.include?(StandardError)
    end
  end
  p Thread.new { deep(ARGV[0], ARGV[1].to_i) }.value
RUBY

# The copy of a class with many modules, an include of a module with many
# prepended ones, and the name that a constant gives a class.
MANY = <<~'RUBY'
  MODULES = Array.new(ARGV[0] == "name" ? 0 : 1200) { ARGV[0] == "copy" ? Module.new : Module.new { prepend(Module.new) } }
  Source = ARGV[0] == "copy" ? Class.new : Module.new
  MODULES.each { |m| Source.include(m) }
  COUNT = ARGV[0] == "name" ? 4_000 : 0
  CLASSES = Array.new(COUNT) { Class.new }
  NAMES = Array.new(COUNT) { |i| :"Name#{i}" }
  $i = -1
  def deep(what)
    case what
    when "copy" then Source.dup
    when "bare" then Class.new.include(Source)
    else
      $i += 1
      Object.const_set(NAMES[$i], CLASSES[$i])
    end
    deep(what)
  end
  def below(k, what) = k == 0 ? deep(what) : below(k - 1, what)
  def after(k, what)
    below(k, what)
  rescue SystemStackError
    return Class.new { include Comparable }.include?(Comparable) unless what == "name"
    last = CLASSES[$i]
    Object.const_set(:"Again#{k}", last)
    ["Again#{k}", NAMES[$i].to_s].include?(last.name)
  end
  p Fiber.new { after(ARGV[1].to_i, ARGV[0]) }.resume
RUBY

# (Fluxpinel's Fiber stack, then CRuby's)
SMALL = { "SPINEL_FIBER_STACK" => "64k", "RUBY_FIBER_VM_STACK_SIZE" => "16384" }.freeze

now = -> { Process.clock_gettime(Process::CLOCK_MONOTONIC) }
cases = %w[include extend prepend].map { |add| [PROGRAM, add, 16] } + %w[copy bare name].map { |what| [MANY, what, 2] }
cases.each do |program, what, n|
  runs = (0...n).map do |k|
    r, w = IO.pipe
    pid = spawn(program == MANY ? SMALL : {}, RbConfig.ruby, "-e", program, what, k.to_s, out: w)
    w.close
    [pid, r]
  end
  give_up = now.() + 60
  answers = runs.map do |pid, r|
    sleep 0.01 until (ended = Process.wait(pid, Process::WNOHANG)) || now.() > give_up
    unless ended
      Process.kill(:KILL, pid)
      Process.wait(pid)
    end
    ended ? r.read : "hung"
  end
  wrong = answers.uniq - ["true\n"]
  wrong -= ["", "hung"] if RUBY_ENGINE == "ruby"   # CRuby can crash there itself, or be slow
  puts what
  p wrong
end
