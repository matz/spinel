# Unmatched String#partition and String#rpartition keep the receiver's
# encoding on their empty elements and check separator compatibility.
p "ab".b.partition("z").map(&:encoding)
p "ab".b.rpartition("z").map(&:encoding)
p "".b.partition("z").map(&:encoding)
p "".b.rpartition("z").map(&:encoding)
p "a\xffb".b.partition("z").map(&:encoding)
p "a\xffb".b.rpartition("z").map(&:encoding)
p "a\xffb".b.partition("a").map(&:encoding)
p "a\xffb".b.rpartition("a").map(&:encoding)
p "a\xffb".b.partition("".b).map(&:encoding)
p "a\xffb".b.rpartition("".b).map(&:encoding)

receiver = "ab".b
a = receiver.partition("z")
p a[1].equal?(a[2]), a[0].equal?(receiver)
b = receiver.rpartition("z")
p b[0].equal?(b[1]), b[2].equal?(receiver)

[["a\xffb".b, "é"], ["é", "\xff".b]].each do |s, sep|
  begin
    s.partition(sep)
    p :ok
  rescue Encoding::CompatibilityError => e
    p [:partition, e.class]
  end
  begin
    s.rpartition(sep)
    p :ok
  rescue Encoding::CompatibilityError => e
    p [:rpartition, e.class]
  end
end

# Boxed String receiver reaches the same runtime helpers.
def run_part(recv, sep)
  [recv.partition(sep).map(&:encoding), recv.rpartition(sep).map(&:encoding)]
end
[1, "ab".b].each do |v|
  p run_part(v, "z") if v.is_a?(String)
end
