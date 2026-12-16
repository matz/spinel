# Boxed object with #to_str into String operations; object without raises TypeError.
class HasToStr
  def initialize(v)
    @v = v
  end
  def to_str
    @v
  end
end

class NoToStr
end

def store_from_poly(arr)
  out = +"init"
  arr.each do |x|
    out.replace(x)
  end
  out
end

p store_from_poly([+"a", HasToStr.new(+"from_to_str")])

def store_bad(arr)
  out = +"init"
  out.replace(arr[1])
  out
rescue TypeError
  "type_error"
end

p store_bad([+"a", NoToStr.new])
