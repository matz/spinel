# A hash pattern's `**rest` over a boxed scrutinee (a param called with a Hash
# and an Integer) binds the pairs not listed in the pattern, not nil.
def kind(v)
  case v
  in {type: :rect, **rest} then "rect #{rest.inspect}"
  in {type: :none, **nil} then "none"
  in {type: :pt, pos: {x:, **more}} then "pt #{x} #{more.inspect}"
  in {**all} then "any #{all.inspect}"
  in [1, *tail] then "arr #{tail.inspect}"
  in [*, 9, *post] then "find #{post.inspect}"
  in Integer then "int"
  end
end
p kind({type: :rect, w: 2, h: 3})   # "rect {w: 2, h: 3}"
p kind({type: :rect})               # "rect {}"
p kind({type: :none})
p kind({type: :none, x: 1})
p kind({type: :pt, pos: {x: 1, y: 2, z: 3}})
p kind({"s" => 1})
p kind([1, 2, 3])
p kind([0, 9, 4, 5])
p kind(1)

# the rest keeps the hash's default, and the subject is left untouched
def rect_rest(v)
  case v
  in {type: :rect, **rest} then [rest, rest[:zz]]
  in Integer then nil
  end
end
h = Hash.new(5)
h[:type] = :rect
h[:w] = 1
p rect_rest(h)
p h
p rect_rest(2)

S = Struct.new(:type, :w)
p kind(S.new(:rect, 4))             # "rect {w: 4}"

def one_line(v)
  v => {type:, **others}
  [type, others]
end
p one_line({type: :a, b: 1})
p one_line({type: :c})
