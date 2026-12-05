# Data#with on a boxed receiver (a Data read out of a container) takes a key
# the run computes, as CRuby's does: a Symbol or a String naming the member,
# evaluated in its place before its value, beside literal keys and a `**`
# operand; a name no member has is CRuby's ArgumentError, a key of another
# kind its TypeError.
Pipe = Data.define(:command, :redirs)
Sub = Data.define(:command, :redirs, :extra)

def graft(node)
  member = node.to_h.keys.first
  node.with(member => "#{node.public_send(member)}!")
end

def tick(tag, v)
  puts "eval #{tag}"
  v
end

list = [Pipe.new(command: "ls", redirs: []), Sub.new(command: "cat", redirs: [], extra: 1)]
list.each { |n| p graft(n) }
list.each { |n| p n.with("command" => "str") }
key = :redirs
list.each { |n| p n.with(command: "lit", key => [1], **{ "command" => "splat wins" }) }
p list[0].with(tick(:key, :command) => tick(:value, "ordered"))

[[:zz, 1], [nil, 1], [42, 1]].each do |k, v|
  begin
    p list[1].with(k => v)
  rescue ArgumentError, TypeError => e
    puts "#{e.class}: #{e.message}"
  end
end

# a key names a member byte for byte: a String with a NUL after a member's
# name is no member, whether the run computes it or the program writes it
nul = "redirs\0x"
list.each do |n|
  begin
    p n.with(nul => 1)
  rescue ArgumentError => e
    puts "#{e.class}: #{e.message.start_with?('unknown keyword')}"
  end
  begin
    p n.with("command\0x" => 1)
  rescue ArgumentError => e
    puts "#{e.class}: #{e.message.start_with?('unknown keyword')}"
  end
end

# a key no member has is named as #inspect writes it, a String in quotes
# whether the run computes it, the program writes it or a `**` carries it
sk = "zz"
list.each do |n|
  begin
    p n.with(sk => 1, "yy" => 2, zz: 3, **{ "xx" => 4 })
  rescue ArgumentError => e
    puts "#{e.class}: #{e.message}"
  end
  p n.with("command" => "str", command: "sym")
end
