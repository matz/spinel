module M2; def hi = :M2; end
class K
  def hi = :K
end
f = ARGV.empty?
(!f) && (class K; include M2; end; 0)
p K.ancestors.first(2), K.include?(M2), K.new.is_a?(M2)
