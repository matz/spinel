# A character set written backwards ("z-a") is CRuby's ArgumentError,
# whose message names the range where both ends are below 256
def t
  yield
rescue ArgumentError => e
  e.message
end
s = +"ab  c "
p t { s.count("z-a") }
p t { s.delete("F-8") }
p t { s.squeeze("^z-a") }
p t { s.strip("F-8") }
p t { s.tr("z-a", "x") }
p t { s.tr("a", "z-a") }
p t { s.tr_s("9-0", "x") }
p t { s.delete("あ-a") }
p t { s.tr("あ-a", "x") }
p t { s.count("a", "c-b") }
p t { s.dup.delete!("z-a") }
p t { s.dup.tr!("z-a", "x") }
