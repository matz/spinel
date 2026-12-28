# A send of a `class << self` accessor or a private class method of a name a top-level def has too
class Base
  class << self
    attr_writer :mark
    attr_reader :mark
    private def hid(a) = [:hid, a]
  end
end
class App < Base; end
class Other; end
def mark = :top
def mark=(v)
  puts "top #{v}"
end
def hid(a) = [:tophid, a]
def tot(a) = [:tot, a]
[Base, App, Other, "x", 3, nil, Base.new].each do |s|
  s.send(:mark=, 5)
  p s.send(:mark), s.send(:hid, 1), s.__send__(:tot, 2)
end
begin
  [Base, Other, 3][ARGV.size].public_send(:hid, 1)
rescue NoMethodError => e
  puts e.message
end
