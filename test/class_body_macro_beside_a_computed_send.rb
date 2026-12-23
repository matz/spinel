# A send of a name the run picks, on a builtin value: its arm for a Symbol
# that is also a class-body macro's name runs no class's macro, so the
# macro's define_method of a parameter's name is no reason to refuse the
# program, though the send passes the count of arguments the macro takes.
# (No Integer here: --int-overflow=promote boxes one, and a send on a boxed
# value may still run a class's method.)
module Macros
  def attribute(name, type)
    define_method(name) { type }
  end
end

class Todo
  extend Macros
  attribute :title, :string
end

class Runner
  def two(r, t, a, b) = r.send(t, a, b)
  def splat(r, t, *a) = r.public_send(t, *a)
  def miss(r, t, a, b) = r.send(t, a, b)
end

first = ARGV.empty?
run = Runner.new
p run.two(3.5, first ? :clamp : :attribute, 4.0, 6.0)
p run.splat("abc", first ? :to_s : :attribute)
p (first ? :to_s : :attribute).to_proc.call(3)
begin
  run.miss("abc", first ? :attribute : :sub, "a", "b")
rescue NoMethodError => e
  puts e.message
end
p Todo.new.title
