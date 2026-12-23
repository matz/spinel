class R
  def self.make! = define_singleton_method(:hi) { "hi #{self}" }
end
class S < R; end
S.make!
puts S.hi
begin; puts R.hi; rescue NoMethodError; puts "nm"; end
