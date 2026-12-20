# A dispatcher with no selected branch has not defined the name.
class Absent
  if ARGV.any?
    def first = 1
  end
  def last = 2
end
begin
  class Absent
    undef_method :first, :last
  end
rescue NameError => e
  p e.name, e.receiver
end
p Absent.new.respond_to?(:last)

class Present
  if ARGV.empty?
    def first = 3
  end
  def last = 4
end
begin
  class Present
    undef first, last
  end
rescue NameError => e
  p e.name, e.receiver
end
p Present.new.respond_to?(:last)

# A successful prefix does not make the checked name optional.
class Other
  def item = 5
end
class Checked
  def start = 6
  if ARGV.empty?
    def item = 7
  end
end
begin
  class Checked
    undef_method :start, :item
  end
rescue NameError => e
  p e.name
end
p Checked.new.respond_to?(:item)

# A duplicate in the skipped suffix cannot make the first edit definite.
class Repeated
  if ARGV.any?
    def first = 1
  end
  def last = 2
  # Neither visibility change replaces the local definition.
  private :last
  public :last
end
begin
  class Repeated
    undef first, last, last
  end
rescue NameError => e
  p e.name
end
p Repeated.new.respond_to?(:last)

# Two rescued edits can both skip the same name. The second suffix
# also guards the alias and both halves of the accessor.
class Guarded
  if ARGV.any?
    def first = 1
    def second = 2
  end
  def last = 3
  alias copy last
  attr_accessor :value
end
begin
  class Guarded
    undef first, last
  end
rescue NameError => e
  p e.name
end
begin
  class Guarded
    undef second, copy, value, value=, last
  end
rescue NameError => e
  p e.name
end
obj = Guarded.new
p obj.respond_to?(:last), obj.respond_to?(:copy)
p obj.respond_to?(:value), obj.respond_to?(:value=)
if obj.respond_to?(:value)
  obj.value = 42
  p obj.value
  p obj.copy
end
