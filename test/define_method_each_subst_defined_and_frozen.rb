# Unrolled define_method loops preserve defined?(v) as "local-variable" and
# share the single frozen String object across reads under frozen string
# literals (so in-place mutation raises FrozenError and equal? holds).

class DmSubstCheck
  [1, 2].each { |n| define_method("def_i_#{n}") { defined?(n) } }
  %w[a b].each { |n| define_method("def_s_#{n}") { defined?(n) } }
  %i[foo bar].each { |n| define_method("def_sym_#{n}") { defined?(n) } }
  %w[a b].each { |n| define_method("both_#{n}") { [defined?(n), n] } }
  %w[a b].each { |n| define_method("call_#{n}") { defined?(n.upcase) } }
  %w[a b].each { |n| define_method("shad_#{n}") { |n| [defined?(n), n] } }
  [1, 2].each { |n| define_method("lam_def_#{n}") { -> { [defined?(n), defined?((n)), defined?(n).frozen?] } } }
  [1, 2].each { |n| define_method("lam_shad_#{n}") { ->(n) { [defined?(n), n] } } }

  %w[a b].each { |n| define_method("mut_#{n}") { n << "!" } }
  ["x", "y"].each { |n| define_method("mutq_#{n}") { n << "!" } }
  %w[a b].each { |n| define_method("get_#{n}") { n } }
  %w[a b].each { |n| define_method("same_#{n}") { n.equal?(n) } }
end

c = DmSubstCheck.new
p [c.def_i_1, c.def_i_2, c.def_s_a, c.def_s_b, c.def_sym_foo]
p c.both_a
p c.call_a
p c.shad_a("override")
p c.lam_def_2.call
p c.lam_shad_2.call(99)

[:mut_a, :mut_b, :mutq_x].each do |m|
  begin
    c.send(m)
  rescue FrozenError => e
    puts "#{m}: #{e.class}: #{e.message}"
  end
end

a = []
2.times { a << c.get_a }
p [a[0].equal?(a[1]), a[0].equal?("a"), a[0].frozen?, c.same_a]

# Unrolled define_method with class << x: body opens a new scope while
# singleton-class expression stays in the enclosing scope.
class DmScTarget
  def tag; :base; end
end

class DmScHost
  %w[a b].each do |n|
    define_method("def_sclass_#{n}") do
      [defined?(class << n; end), defined?(class << n.upcase; end), n]
    end
  end

  [1, 2].each do |n|
    define_method("sclass_body_#{n}") do
      class << self
        n = 99
        p n
      end
      n
    end
  end

  [1, 2].each do |n|
    define_method("sclass_local_#{n}") do
      x = DmScTarget.new
      class << x
        def tag; :sing; end
      end
      [x.tag, n]
    end
  end
end

dm_sc = DmScHost.new
p [dm_sc.def_sclass_a, dm_sc.def_sclass_b]
p [dm_sc.sclass_body_1, dm_sc.sclass_body_2]
p [dm_sc.sclass_local_1, dm_sc.sclass_local_2]
