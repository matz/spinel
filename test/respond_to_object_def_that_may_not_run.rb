class Object
  begin; rescue StandardError; def zz() = 1; end
  def yy = 2 if ARGV.size > 5
end
class K; end
class L; def zz = 3; end
class M < K; end
p Object.new.respond_to?(:zz), K.new.respond_to?(:zz), "s".respond_to?(:zz), L.new.respond_to?(:zz), M.new.respond_to?(:zz)
p 1.respond_to?(:yy), K.new.respond_to?(:yy), [1].respond_to?(:yy, true), 1.5.respond_to?(:yy), :s.respond_to?(:yy)
