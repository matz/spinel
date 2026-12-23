class Alternate
  def update(options)
    :ok
  end
end
s = +"new"
[{a: +"old"}, Alternate.new].each do |h|
  h.update(a: s) { |_, old, value| value << "?"; old }
  p s
end
