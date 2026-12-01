def capture(&b)
  b
end

def forward(&)
  capture(&)
end

pr = forward { |secret_param, opt_param = 1| [secret_param, opt_param] }
m = ARGV.empty? ? :parameters : :class
ps = pr.send(m)
p ps
p ps[0][0] == "opt".to_sym
p ps[0][1] == "secret_param".to_sym
p ps[1][1] == "opt_param".to_sym
