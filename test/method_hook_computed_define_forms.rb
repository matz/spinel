# A method hook that returns ahead of a define_method by a computed name,
# made by define_singleton_method, by define_method in `class << self`, by an
# extended module, and by an alias in a reopening or in `class << K`
class Dsm
  define_singleton_method(:method_added) do |n|
    next if n.start_with?("w_")
    define_method("w_#{n}") { 1 }
  end
  def w_x = 1
end
p Dsm.new.w_x

class Dm
  class << self
    define_method(:method_added) do |n|
      next if n.start_with?("w_")
      define_method("w_#{n}") { 1 }
    end
  end
  def w_x = 2
end
p Dm.new.w_x

module Hook
  def method_added(n)
    return if n.start_with?("w_")
    define_method("w_#{n}") { 1 }
  end
end
class Ext
  extend Hook
  def w_x = 3
end
class Ext2
  extend Hook
  def w_x = 4
end
p Ext.new.w_x, Ext2.new.w_x

class Single
  define_singleton_method(:singleton_method_added) do |n|
    next if n == :singleton_method_added || n.start_with?("w_")
    define_method("w_#{n}") { 1 }
  end
  def self.w_x = 5
end
p Single.w_x

class Later
  def self.hook(n)
    return if n.start_with?("w_")
    x = define_method("w_#{n}") { 1 }
    p x
  end
end
class Later
  class << self
    alias method_added hook
  end
  def w_x = 6
end
p Later.new.w_x

module Space
  class Later
    def self.hook(n)
      return if n.start_with?("w_")
      [1].each { |i| define_method("w_#{n}#{i}") { i } }
    end
    class << Later
      alias method_added hook
    end
    def w_x = 7
  end
end
p Space::Later.new.w_x
