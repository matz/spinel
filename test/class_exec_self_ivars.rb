# class_exec, instance_exec and their eval forms on a class method's own
# self read and write the class's instance variables.
class P
  @c = 3
  @h = nil
  def self.bare = class_exec { @c }
  def self.on_self = self.class_exec { @c }
  def self.mod = class_eval { @c }
  def self.ie = instance_exec { @c }
  def self.args = class_exec(1) { |a| [a, @c] }
  def self.named = class_exec { [self, name, @c] }
  def self.iter = [1, 2].map { |i| class_exec { @c + i } }
  def self.bump = class_exec { @c += 1 }
  def self.nest = class_exec { instance_exec { @c += 1 } }
  def self.set = instance_exec(7) { |v| @c = v }
  def self.get = @c
  def self.add(v) = class_exec(v) { |x| (@h ||= []) << x }
  def self.multi = class_exec { @a, @b = 1, 2; [@a, @b] }
  def self.meth = class_exec { get }
end

class Q < P
  @c = 100
end

p P.bare, P.on_self, P.mod, P.ie, P.args, P.named, Q.named
p P.iter, Q.iter
p P.bump, P.nest, P.get, Q.nest, Q.get
p P.set, P.get
p P.add(1), P.add(2)
p P.multi, P.meth, Q.meth

module M
  @n = 5
  def self.bare = module_exec { @n }

  class << self
    def bump = instance_eval { @n += 1 }
  end
end
p M.bare, M.bump, M.bump, M.bare

# a module's ivar beside a class that has one of the same name and another type
class Other
  def initialize = @count = :other
  def count = @count
end
module Tally
  @count = 3
  def self.read = class_exec { @count }
  def self.check = class_exec { @count.frozen? }
  def self.bump = instance_exec { @count += 1 }
  def self.nest = class_exec { [class_exec { @count }, instance_eval { @count }] }
end
p Tally.read, Tally.check, Tally.bump, Tally.read, Other.new.count
p Tally.nest
