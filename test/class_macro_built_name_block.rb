# A class macro that defines a method of its own block, under a name it builds.
class Shell
  class << self
    def commands = @commands ||= {}

    def command(name, desc, &blk)
      commands[name] = desc
      define_method("cmd_#{name}", &blk)
    end
  end

  command(:go, "goes") { |x, to: "here"| "go #{x} #{to} #{@log.size}" }
  command :stop, "stops" do
    @log << :stop
    "stopped"
  end

  def initialize = @log = []
  def run(name, *args, **opts) = public_send("cmd_#{name}", *args, **opts)
end
s = Shell.new
puts s.run(:stop), s.run(:go, 3), s.run(:go, 3, to: "there")
p Shell.commands, Shell.instance_methods(false).sort

# the method's own arity, return and self
class Checks
  def self.check(name, &blk) = define_method(:"check_#{name}", &blk)
  check(:sign) { |x| return "neg" if x < 0; next "zero" if x == 0; "pos" }
  check(:who) { [self.class, helper] }
  check(:size) { |v = 2, *rest| [v * @k, rest] }
  def initialize = @k = 3
  def helper = "h#{@k}"
end
c = Checks.new
p c.check_sign(-1), c.check_sign(0), c.check_sign(1), c.check_who, c.check_size, c.check_size(5, 6, 7)
begin
  c.check_sign
rescue ArgumentError => e
  puts e.message
end

# from a module the class extends, with a guard, and beside a block of the macro's own
module Dsl
  K = "dsl"

  def step(name, on: true, &blk)
    return unless on
    if blk
      define_method("step_#{name}", &blk)
    else
      define_method("step_#{name}") { "pending" }
    end
  end
end

class Plan
  K = "plan"
  extend Dsl
  step(:one) { K }
  step :two
  step(:three, on: false) { 3 }
end
p Plan.new.step_one, Plan.new.step_two, Plan.new.respond_to?(:step_three)
