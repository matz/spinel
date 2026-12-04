# A def in a block that never runs defines nothing, so a call of the class
# method it alone would have defined is a call of a method the program
# defines nowhere: CRuby's NoMethodError when the call runs, as `A.cm` is
# with no def at all, or with the def under `if false`.
class A
  def self.skip; end
  skip { def self.cm = 2 }
end
begin
  p A.cm
rescue NoMethodError => e
  puts e.message
end
