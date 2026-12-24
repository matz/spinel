# What `<%= name %>` names: a word of Ruby is that word and not the Hash's
# entry, a name may be non-ASCII, and a key that cannot name a local is
# refused.
require "erb"
def show(template, vars = {})
  p ERB.new(template).result_with_hash(vars)
rescue NameError, TypeError => e
  puts "#{e.class}: #{e.message.sub(/ for #<.*| for ERB\z/, "")}"
rescue SyntaxError
  puts "SyntaxError"
end
show("[<%= nil %>]", { nil: 3 })
show("[<%= true %><%= false %>]", { true: 3 })
show("[<%= self %>]", { self: 1 })
show("<%= if %>", { if: 1 })
show("<%= class %>", { class: 1 })
show("<%= klass %>", { klass: "c", class: 1 })
show("<%= é %>-<%= 名前 %>", { "é" => 1, "名前": "matz" })
show("<%= x %>", { x: 1, "x" => 2 })
show("<%= x %>", { "x" => 2, x: 1 })
show("<%= x %>", { x: nil })
show("<%= missing %>")
show("a", { "1a" => 1 })
show("a", { "Name" => 1 })
show("a", { "a b" => 1 })
show("a", { 5 => 1 })
show("a", { nil => 1 })
