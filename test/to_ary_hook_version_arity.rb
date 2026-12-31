# The boxed conversion calls the version active now, even when the last
# definition of to_ary requires an argument.
class Parts
  def to_ary = [1, 2]
end
class Child < Parts; end
class Extra < Parts
  def to_ary = [4, 5]
end

parts = Parts.new
p [0] + parts
p [0].replace(parts)
p [0] <=> parts
p [parts, 3].join(" ")
def append(x)
  [0].concat(x, [3])
end
p append(parts)
p append(Child.new)
p append(Extra.new)

class Parts
  def to_ary(value) = [value]
end
begin
  p [parts].join(" ")
rescue ArgumentError => error
  p error.message
end
p append(Extra.new)
begin
  p append(Child.new)
rescue ArgumentError => error
  p error.message
end
