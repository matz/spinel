# A program whose own Hash#delete keeps the key: system's own code then
# leaves exception: in spawn's options, which CRuby's system never does.
# The check of unknown keys is left out for such a program.
class Hash
  def delete(k) = self[k]
end
p system("sh", "-c", "exit 0", exception: true)
p({ a: 1 }.delete(:a))
