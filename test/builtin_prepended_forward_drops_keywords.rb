# A prepended initialize on Time that drops the keyword rest forwards only
# positional arguments to `super`, so `in:` is dropped and the resulting
# Time uses local time rather than the dropped offset.
module Drop
  def initialize(*a, **kw, &b) = super(*a, &b)
end
Time.prepend(Drop)
p Time.new(2000, 1, 1, in: "+09:00").utc_offset == Time.new(2000, 1, 1).utc_offset
p Time.new(2000, 1, 1, in: "+09:00").utc_offset != 9 * 3600 || Time.new(2000, 1, 1).utc_offset == 9 * 3600
