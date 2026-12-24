# __send__ with a name the run computes and a splat of Strings: a method it
# may reach takes an Array or a Hash where the splat holds Strings; the call
# that reaches the method the name gives runs as CRuby's
class Box
  def initialize(v) = @v = v
  def v = @v
end
class Todo
  def add(title) = "added #{title}"
end
def run_public(target, name, args)
  [target.class, name, args.size]
end
def run_hash(target, opts)
  opts.size
end
def run_raw(target, name, args = [])
  target.__send__(Box.new(name).v, *args)
end
todo = Todo.new
p run_public(todo, "add", ["eggs"])
p run_hash(todo, { a: 1 })
p run_raw(todo, "add", ["tea"])
p run_raw(todo, "add", ["milk"])
