# method can call an inherited private def. public_method must reject it
# at capture unless a nearer public implementation answers.
class Object
  private def hidden_mark = :root
end
class Marked
  def self.hidden_mark = :singleton
  def hidden_mark = :instance
end
class Plain; end

[Marked, Plain, String, Marked.new, Plain.new, 42].each do |v|
  p v.method(:hidden_mark).call
  begin
    p v.public_method(:hidden_mark).name
  rescue NameError => e
    p e.message
  end
end
