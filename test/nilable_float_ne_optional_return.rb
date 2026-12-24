# A Float reopening's != that may answer nil, on a receiver that may be nil:
# the method's optional Float boxes beside nil's own boolean.
class Float
  def !=(o)
    return nil if o.zero?
    1.5
  end
end
def differ(v, o) = v != o
p differ(4.0, 3), differ(4.0, 0), differ(nil, 3)
