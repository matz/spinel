# A send whose name, known only at run time, is neither a Symbol nor a
# String: CRuby raises TypeError ("... is not a symbol nor a string"),
# not NoMethodError naming the value's text.
class Audit; end
class Host
  def hi = 1
end
[:hi, "hi", Audit.new, nil, 3].each do |n|
  begin
    p Host.new.send(n)
  rescue TypeError, NoMethodError => e
    puts e.class
  end
end
