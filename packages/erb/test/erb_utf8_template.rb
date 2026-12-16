# A template whose text is not ASCII renders the same as an ASCII
# one: the tags, the literal `<%%`, and both trim_mode "-" strips are
# read off the template around multi-byte characters, and the escapes
# answer for UTF-8 and binary text alike. Answers are compared rather
# than printed, so the test does not depend on how inspect writes a
# non-ASCII String.
require "erb"

p ERB.new("あ<%= v %>い<%= v %>う").result_with_hash(v: "X") == "あXいXう"
p ERB.new("あ\n  <%= v -%>\nい <%% literal %%>\n", trim_mode: "-").result_with_hash(v: 42) == "あ\n  42い <% literal %%>\n"
p ERB.new("x\n    <%- -%>\ny <%- %>z\n", trim_mode: "-").result_with_hash({}) == "x\ny z\n"
p ERB.new("あ <%= v -%>\r\nい", trim_mode: "-").result_with_hash(v: 1) == "あ 1い"
p ERB.new("<%= v %>\r\nnext", trim_mode: "-").result_with_hash(v: 1) == "1\r\nnext"
p ERB.new("あいうえお").result_with_hash({}) == "あいうえお"
p ERB.new("<%= a %><%= b %>").result_with_hash(a: "あ", b: "い") == "あい"
p ERB.new("").result_with_hash({}) == ""
p ERB.new("a<%%").result_with_hash({}) == "a<%"
p ERB.new("<%--%>\nx", trim_mode: "-").result_with_hash({}) == "x"
p ERB.new("<%= v -%>\r", trim_mode: "-").result_with_hash(v: 1) == "1\r"
p ERB.new("<%= v %>".freeze).result_with_hash(v: 1) == "1"

p ERB::Util.html_escape(%(<a href="x">'&'</a> あいう)) == "&lt;a href=&quot;x&quot;&gt;&#39;&amp;&#39;&lt;/a&gt; あいう"
p ERB::Util.html_escape("あいうえお") == "あいうえお"
p ERB::Util.html_escape("") == ""
p ERB::Util.html_escape("<".freeze) == "&lt;"
p !ERB::Util.html_escape("<".freeze).frozen?
p ERB::Util.url_encode("あ い&=%") == "%E3%81%82%20%E3%81%84%26%3D%25"
p ERB::Util.url_encode("abc-_.~") == "abc-_.~"

p ERB::Util.html_escape("\xFF<".b) == "\xFF&lt;".b
p ERB::Util.html_escape("<\xFF".b) == "&lt;\xFF".b
p ERB::Util.html_escape("\xFF".b) == "\xFF".b
p ERB::Util.html_escape("\xFF<".b).encoding == Encoding::BINARY
p ERB::Util.url_encode("\xFF ".b) == "%FF%20"
p ERB::Util.url_encode("\xFF ".b).encoding == Encoding::BINARY
p ERB.new("\xFF<%= v %>".b).result_with_hash(v: 1) == "\xFF1".b

# Text that is not valid UTF-8 is still text: the escapes work on its
# bytes and the renderer copies the stray bytes through.
p ERB::Util.html_escape("\xFF<") == "\xFF&lt;"
p ERB::Util.html_escape("<\x80") == "&lt;\x80"
p ERB::Util.url_encode("a\x80") == "a%80"
p ERB::Util.url_encode("\xFF\x80") == "%FF%80"
p ERB.new("<%%\x80").result_with_hash({}) == "<%\x80"
p ERB.new("a\x80b<%= v %>").result_with_hash(v: 1) == "a\x80b1"
p ERB.new("<%= v %>\x80").result_with_hash(v: 1) == "1\x80"
p ERB.new("a\xFF<%= v %>").result_with_hash(v: "あ") == "a\xFFあ"
p ERB.new("<%= v %>".b).result_with_hash(v: "あ").encoding == Encoding::UTF_8
p ERB.new("<%= v %>").result_with_hash(v: "\xFF".b).encoding == Encoding::BINARY
p ERB.new("hello".b).result_with_hash({}).encoding == Encoding::BINARY
