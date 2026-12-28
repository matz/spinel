# A super in a copy hook reaches Kernel's method of the name. A class below
# BasicObject has none unless it includes Kernel: NoMethodError.
class Blank < BasicObject
  def initialize_copy(o)
    super
    :copy
  end
  def initialize_dup(o)
    super
    :dup
  end
  def initialize_clone(o)
    super
    :clone
  end
  def copy(o) = initialize_copy(o)
  def dup_from(o) = initialize_dup(o)
  def clone_from(o) = initialize_clone(o)
end
def try
  p yield
rescue NoMethodError => e
  puts e.message
end
try { Blank.new.copy(Blank.new) }
try { Blank.new.dup_from(Blank.new) }
try { Blank.new.clone_from(Blank.new) }

class WithKernel < BasicObject
  include ::Kernel
  def initialize_copy(o) = ::Kernel.puts("copy")
  def initialize_dup(o)
    super
    :dup
  end
  def dup_from(o) = initialize_dup(o)
end
try { WithKernel.new.dup_from(WithKernel.new) }

class Plain
  def initialize_dup(o)
    super
    puts "plain dup"
  end
end
Plain.new.dup
