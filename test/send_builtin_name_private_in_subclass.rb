# A send by a run-time name on self, in a class whose subclass defines a
# method that has a builtin's name (Array#concat and String#concat).
class Page
  def run(name, args)
    public_send(name, *args)
  end

  def run_any(name, args)
    __send__(name, *args)
  end
end

class Home < Page
  def show(text)
    "show #{text}"
  end

  private

  def concat(text)
    "concat #{text}"
  end
end

page = Home.new
puts page.run("show", ["a"])
puts page.run_any("concat", ["b"])
begin
  page.run("concat", ["c"])
rescue NoMethodError => e
  puts e.message
end
begin
  page.run_any("concat", [])
rescue ArgumentError => e
  puts e.message
end
