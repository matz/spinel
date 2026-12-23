module M; def m = :m; end
class K; include M if ARGV.empty?; end
p K.include?(M), K.new.is_a?(M), K.ancestors.first(2), K.new.respond_to?(:m)
p (K.new.m rescue :none)
