# `f = opts[:key]; f.to_proc` where the program spells the key nowhere but
# in its read: the key under which the Symbol arrived is put together at
# run time.
def first(o) = (f = o[:c_first]) ? f.to_proc.call("ab") : nil
p first({ other: :size })
p first({ "first" => :reverse }.to_h { |k, v| [:"c_#{k}", v] })

def second(o) = (f = o[:d_second]) ? f.to_proc.call("ab") : nil
p second({ other: :size })
p second({ second: :upcase }.transform_keys { |k| :"d_#{k}" })

def third(o) = (f = o[:e_third]) ? f.to_proc.call("ab") : nil
p third({ other: :size })
p third({ "third" => :reverse }.each_with_object({}) { |(k, v), h| h["e_#{k}".to_sym] = v })

def fourth(o) = (f = o[:f_fourth]) ? f.to_proc.call("ab") : nil
def put(h, k, v) = (h[k] = v; h)
p fourth({ other: :size })
p fourth(put({}, :"f_#{"fourth"}", :swapcase))

def fifth(o) = (f = o[:g_fifth]) ? f.to_proc.call("ab") : nil
p fifth({ other: :size })
p fifth({ "fifth" => :reverse }.transform_keys { |k| "g_#{k}" }.transform_keys(&:to_sym))

def sixth(o) = (f = o[:h_sixth]) ? f.to_proc.call("ab") : nil
p sixth({ other: :size })
p sixth(["sixth"].map { |x| ("h_" + x).to_sym }.zip([:capitalize]).to_h)

# the parts written do not make the key
def other(o) = (f = o[:i_other]) ? f.to_proc.call("ab") : nil
p other({ "x" => :reverse, other: :size }.transform_keys { |k| :"j_#{k}" })
