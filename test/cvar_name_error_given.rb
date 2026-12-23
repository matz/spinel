# NameError#name of a literal class variable name: the String the call was
# given where no Symbol of it is written; a NUL stays in the message.
class A
  @@a = 1
end

def t
  yield
rescue NameError => e
  p [e.name, e.message]
end

t { A.class_variable_get("@@nope") }
t { A.class_variable_get(:@@gone) }
t { A.class_variable_get("@@gone") }
t { A.remove_class_variable("@@not") }
t { A.class_variable_get("zz") }
t { A.class_variable_get(:yy) }
# (the message with its NUL shown)
def nul
  yield
rescue NameError => e
  puts e.message.tr("\0", "0")
end

nul { A.class_variable_get("@@no\0pe") }
nul { A.class_variable_defined?("@@a\0") }
nul { A.class_variable_set("@@a\0", 2) }
p A.class_variable_get(:@@a)
