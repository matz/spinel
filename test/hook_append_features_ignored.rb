module M
  def self.included(b); puts "inc #{b}"; end
  def self.extend_object(o) = puts("eo")
  def self.append_features(b) = puts("af")
end
class K; end
K.include(M)
K.extend(M)
