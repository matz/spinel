# A class macro hands the block it is given on by an anonymous `&`.
class Shell
  def self.command(name, &) = define_method(name, &)
  def self.on(name, &) = define_method("on_#{name}", &)
  def self.scope(name, &) = define_singleton_method(name, &)
  def self.maybe(name, want, &)
    if want
      define_method(name, &)
    end
  end

  def self.noted(name, *, &)
    define_method(name, &)
    note(*)
  end
  def self.note(*names) = p(names)

  def initialize = @v = 7

  command(:go) { |x, *rest, k: 1| [@v, x, rest, k] }
  on(:open) { |x = 3| "open #{x} #{@v}" }
  scope(:all) { |n = 2| [name, n] }
  maybe(:yes, true) { @v + 1 }
  noted(:tag, :a, "b") { |x| x * 2 }
end

s = Shell.new
p s.go(1), s.go(1, 2, k: 3)
p s.on_open, s.on_open(4)
p Shell.all, Shell.all(5)
p s.yes, s.tag(4)

class Quiet < Shell
  def initialize = @v = 0
end
p Quiet.new.yes, Quiet.all
