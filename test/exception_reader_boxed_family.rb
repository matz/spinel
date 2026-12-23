def box(v) = [v, 1][0]
def t(label)
  r = yield
  p [label, r]
rescue NoMethodError => e
  p [label, :nomethod, e.message]
end
le = LoadError.new("no zork")
t(:load_path) { box(le).path }
ke = begin; {}.fetch(:k); rescue KeyError => e; e; end
t(:key_key) { box(ke).key }
t(:key_receiver) { box(ke).receiver }
ne = begin; undefined_x; rescue NameError => e; e; end
t(:name_name) { box(ne).name }
t(:name_receiver) { box(ne).receiver.class }
nme = begin; 1.zork; rescue NoMethodError => e; e; end
t(:nomethod_name) { box(nme).name }
t(:nomethod_args) { box(nme).args }
se = SystemExit.new(3, "bye")
t(:exit_status) { box(se).status }
t(:exit_success) { box(se).success? }
si = begin; [].each.next; rescue StopIteration => e; e; end
t(:stop_result) { box(si).result }
ut = begin; throw :zz; rescue UncaughtThrowError => e; e; end
t(:throw_tag) { box(ut).tag }
t(:throw_value) { box(ut).value }
fe = begin; "a".freeze << "b"; rescue FrozenError => e; e; end
t(:frozen_receiver) { box(fe).receiver }
nk = begin; case {a: 1}; in {b:} then 1; end; rescue NoMatchingPatternKeyError => e; e; end
t(:npk_key) { box(nk).key }
t(:npk_matchee) { box(nk).matchee }
f = File.open(__FILE__)
[f, le, 3].each do |x|
  begin
    p x.path.class
  rescue NoMethodError => e
    p e.message
  end
end
f.close
