# A method_added hook runs the method, which changes the local the next name is
# made of. (CRuby: [:s_x, :s_xz=].)
class A
  def self.method_added(m) = (new.send(m) if m.to_s.end_with?("_x"); super)
  [:x].each do |m|
    n = +"s_#{m}"
    define_method(n) { n << "z" }
    define_method("#{n}=") { |v| n }
  end
end
p A.instance_methods(false).sort
