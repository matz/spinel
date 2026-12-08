# Regression coverage for dedit_vis_values tracing dynamic visibility names
# through locals, conditionals, and helper methods with early returns.

class VisBox
  def self.choose_vis(hide)
    return :private if hide
    :public
  end

  def self.apply_vis(hide, name_a, name_b)
    v1 = hide ? :private : :public
    send(v1, name_a)
    v2 = choose_vis(hide)
    send(v2, name_b)
  end

  def secret_a; "a"; end
  def secret_b; "b"; end
end

box = VisBox.new
p box.secret_a
p box.secret_b
VisBox.apply_vis(true, :secret_a, :secret_b)
begin
  p box.secret_a
rescue NoMethodError
  p :private_a
end
begin
  p box.secret_b
rescue NoMethodError
  p :private_b
end
VisBox.apply_vis(false, :secret_a, :secret_b)
p box.secret_a
p box.secret_b
