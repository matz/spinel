# A forwarder reached only by a send with a run-time name keeps its arguments
class K < String
  def chomp(...) = super
  def delete_prefix(...) = super
end
%i[chomp].each do |m|
  p K.new("ab").send(m, "b")
end
%i[delete_prefix].each do |m|
  p K.new("ab").send(m, "a")
end

%i[chomp delete_prefix].each do |m|
  begin
    K.new("ab").send(m, sep: "a")
  rescue TypeError => e
    p [e.class, e.message]
  end
end
