# define_singleton_method on self in a module body with a Method value for
# its body (`&method(:x)`): the method runs the Method, taking its
# parameters, keywords and block.
module Own
  def self.show(t, k: 1) = "own #{t} #{k} #{self} #{block_given? ? yield : '-'}"
  shown = method(:show)
  define_singleton_method(:render, &shown)
end
p Own.render("c"), Own.render("d", k: 2), Own.render("e") { "blk" }
begin; Own.render; rescue ArgumentError => e; puts "ArgumentError #{e.message}"; end
