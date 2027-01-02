# The count of arguments a copy hook's super checks where no version of the
# hook above it has run is the compiler's own: a program's Integer#== and
# Integer#+ are not asked.
class Integer
  def ==(o) = false
  def +(o) = 7
end
class Base; end
class Sub < Base
  def initialize_clone(o, freeze: nil)
    super
    puts "sub clone"
  end
  def initialize_dup(*a)
    super
    puts "sub dup"
  end
end
Sub.new.clone
Sub.new.dup
class Base
  if ARGV.empty?
    def initialize_clone(o, freeze: nil)
      super
      puts "base clone"
    end
    def initialize_dup(*a)
      super
      puts "base dup"
    end
  end
end
Sub.new.clone
Sub.new.dup
