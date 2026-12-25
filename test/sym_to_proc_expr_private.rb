class Foo
  def pub = 2
  private def secret = 1
end
def pick = ("sec" + "ret").to_sym
r = begin
  pick.to_proc.call(Foo.new)
rescue NoMethodError => e
  "NoMethodError"
end
p r
