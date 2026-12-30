# A method that every branch of nested conditions defines is there whichever
# way they go, so a question by a name known at run time only is answered.
class Cache
  s = ARGV.size.to_s
  if s.respond_to?(:-@)
    if ((-s).equal?(s) && (-s.dup).equal?(s)) || s.size == 1
      def look(f) = [f, 1]
    else
      def look(f) = [f, 2]
    end
  else
    def look(f) = [f, 3]
  end

  class << self
    if ARGV.size > 5
      def pick = :many
    else
      unless ARGV.empty?
        def pick = :some
      else
        def pick = :none
      end
    end
  end
end

def asks?(object, name) = object.respond_to?(name)
names = %w[look pick none]
p Cache.new.look(1), Cache.pick
p names.map { |n| asks?(Cache.new, n) }, names.map { |n| asks?(Cache, n) }, asks?(5, "look"), asks?(5, "abs")
p Cache.instance_methods(false), Cache.singleton_methods
