# ...and in a program whose one refine a fold of its branch dropped
module M
  if RUBY_VERSION < "2"
    refine Array do
      def dclone = 1
    end
  end
end
using M
puts "ok"
p [1].respond_to?(:dclone)
