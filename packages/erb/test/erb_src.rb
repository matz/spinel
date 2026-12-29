# ERB#src is the Ruby source CRuby's ERB compiles the template to: text,
# `<%= %>`, `<% %>`, comment tags, `<%%`, trim_mode "-" and eoutvar.
# `require "erb/compiler"` gives it: that file has the compiler.
require "erb"
require "erb/compiler"

p ERB.new("a <%= name %> b").src
p ERB.new("<% rows.each do |r| %>[<%= r %>]<% end %>\n").src
p ERB.new("x<%# note %>y <%% z %%>\n").src
p ERB.new("a\n<%- 2.times do |i| -%>\n  <%- if i > 0 -%>\n[<%= i %>]\n  <%- end -%>\n<%- end -%>\nb", trim_mode: "-").src
p ERB.new("\"q\" \\ \#{z} <%= \"s\" %>").src
p ERB.new("<%= v %>", eoutvar: "@out").src
p ERB.new("").src
p ERB.new("no tags\n").src
erb = ERB.new("<%= 1 %>")
p erb.src.equal?(erb.src), erb.src.frozen?
# a later change of the caller's name does not reach the source
name = +"@buf"
erb = ERB.new("<%= 1 %>", eoutvar: name)
name << "x"
p erb.src
p ERB.new("<%= 1 %>", eoutvar: :@sym).src
