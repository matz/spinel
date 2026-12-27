# Tags that hold no code need no eval: comments, empty tags and the literal
# `<%%` render through result too. A tag that is not closed is text.
require "erb"
p ERB.new("a<%%b").result
p ERB.new("a<%# c %>b<% %>c").result
p ERB.new("<%%= x %>").result
p ERB.new("a\n<%# c -%>\nb", trim_mode: "-").result
p ERB.new("<%# a %%> b %>c").result
p ERB.new("a <% b").result
p ERB.new("a <%# b\nc %%> <%% d").result
ERB.new("<%# note %>ran\n").run
[
  "<%= x", "a <%= x %> b <%= y", "a <% b", "a <%", "a <%=", "é <% ü",
  "<%# a <% b %> c", "a%%>b", "a%>b", "a<%%%>b",
].each { |t| p ERB.new(t).result_with_hash(x: 1) }
p ERB.new("a <%- b\nc", trim_mode: "-").result_with_hash({})
