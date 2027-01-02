# An alias whose name is removed, undefined, aliased again or redefined
# beside a prepended method of the same name.
module Q
  def go(*a)
    p :q
    super
  end
end

class Removed
  prepend Q
  def set(*a) = p(:set)
  alias go set
  remove_method :go
end

class Undefined
  prepend Q
  def set(*a) = p(:set)
  alias go set
  undef_method :go
end

class Twice
  def set(*a) = p(:set)
  alias go set
  alias go2 go
  prepend Q
end

class Maybe
  prepend Q if ARGV.empty?
  def set(*a) = p(:set)
  alias go set
  def set(*a) = p(:later)
end

class Never
  prepend Q if ARGV.size > 3
  def set(*a) = p(:set)
  alias go set
  define_method(:set) { |*a| p :defined }
end

[-> { Removed.new.go }, -> { Undefined.new.go }].each do |f|
  f.call
rescue NoMethodError
  puts "NoMethodError"
end
Twice.new.go2
Maybe.new.go
Maybe.new.set
Never.new.go
Never.new.set
