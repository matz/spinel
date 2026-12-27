# a method undefined in NilClass, TrueClass or FalseClass, with a def that never runs beside the undef
class NilClass
  def index = :n
end
class NilClass
  undef_method :index
  (def index() = :sym) if ARGV.size > 99
end
class TrueClass
  def index = :t
end
class TrueClass
  undef_method :index
  (def index() = :sym) if ARGV.size > 99
end
class FalseClass
  def index = :f
end
class FalseClass
  undef_method :index
  (def index() = :sym) if ARGV.size > 99
end
[nil, true, false, [7, 1]].each do |v|
  p v.index { |x| x == 1 }
rescue NoMethodError => e
  puts e.message
end
