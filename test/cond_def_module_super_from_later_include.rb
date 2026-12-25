def f = ARGV.empty?
module A; z = f && (def chosen = :a); end
module B; def chosen = [:b, (super rescue $!.class)]; end
class K; include A; include B; end
p K.new.chosen
