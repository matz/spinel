class Foo
  def step(to: 0, by: 1) = "foo #{to} #{by}"
end
puts Foo.new.step(by: 3)
