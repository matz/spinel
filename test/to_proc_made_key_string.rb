# ...and where a String's method makes the text of it
def run(o) = (f = o[:cb]) ? f.to_proc.call("ab") : nil
p run({ other: :size })
p run({ "x-cb" => :reverse }.transform_keys { |k| k.delete_prefix("x-").to_sym })
p run({ "CB" => :upcase }.to_h { |k, v| [k.downcase.to_sym, v] })
p run({ "x-cb" => :swapcase }.transform_keys { |k| k.split("-").last.to_sym })
p run({ "x-cb" => :capitalize }.transform_keys { |k| k[2..].to_sym })
