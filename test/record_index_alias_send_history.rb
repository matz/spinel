Row = Struct.new(:x)
def Row.wrap
  send(:saved, 3)
rescue NoMethodError => e
  [e.name, e.args, e.receiver]
end
p Row.wrap
hook = begin
  def Row.method_missing(name, *args) = [name, args]
end
p hook
p Row.wrap
class << Row
  remove_method :method_missing
end
p Row.wrap
def Row.method_missing(name, *args) = :replaced
p Row.wrap
def Row.saved(n) = n * 2
p Row.wrap
class << Row
  alias saved []
end
p Row.wrap
