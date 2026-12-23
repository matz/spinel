# Gem::Requirement and Gem::Version#release / #bump match RubyGems' constraint
# parsing and satisfaction checks (including pessimistic ~> and prereleases).
%w[1 1.2 1.2.3 1.0.0 8.2.0.alpha 0.0.1 1.2.3.4.rc1].each do |v|
  gv = Gem::Version.new(v)
  p [v, gv.release.to_s, gv.bump.to_s]
end

p Gem::Requirement.default.to_s
p Gem::Requirement.new.to_s
p Gem::Requirement.new.none?
p Gem::Requirement.new(">= 1.0").none?
p Gem::Requirement.new("1.2").as_list
p Gem::Requirement.new(">= 1.0", "< 2.0").as_list
p Gem::Requirement.new([">= 8.2.0.alpha", "< 8.3"]).satisfied_by?(Gem::Version.new("8.2.0.alpha"))
p Gem::Requirement.new("~> 8.2.0.alpha").satisfied_by?(Gem::Version.new("8.2.0.alpha"))
p Gem::Requirement.new("~> 8.2.0.alpha").satisfied_by?(Gem::Version.new("8.2.0"))
p Gem::Requirement.new("~> 8.2.0.alpha").satisfied_by?(Gem::Version.new("8.3.0"))
p Gem::Requirement.new("~> 1.2.0").satisfied_by?(Gem::Version.new("1.3.0.alpha"))
p Gem::Requirement.new("~> 1.2.0.alpha").satisfied_by?(Gem::Version.new("1.2.0.beta"))
p Gem::Requirement.new("~> 1.2.0").satisfied_by?(Gem::Version.new("1.2.0.alpha"))
p Gem::Requirement.new("~> 1.2") === Gem::Version.new("1.5")
p Gem::Requirement.new("~> 1.2") =~ Gem::Version.new("2.0")
p Gem::Requirement.new("!= 1.0").satisfied_by?(Gem::Version.new("1.0"))
p Gem::Requirement.new("!= 1.0").satisfied_by?(Gem::Version.new("1.1"))
p Gem::Requirement.new("<= 1.0").satisfied_by?(Gem::Version.new("1.0"))
p Gem::Requirement.new("> 1.0").satisfied_by?(Gem::Version.new("1.0"))
p Gem::Requirement.create("~> 1.0").to_s
p Gem::Requirement.create(Gem::Requirement.new(">= 2.0")).to_s
p Gem::Requirement.create(Gem::Version.new("1.2")).as_list
p Gem::Requirement.create(nil).as_list
p Gem::Requirement.new(">= 1.0.pre").prerelease?
p Gem::Requirement.new(">= 1.0").prerelease?
p Gem::Requirement.new(">= 1.0", ">= 1.0").as_list
p Gem::Requirement.new(">= 1.0", "< 2.0") == Gem::Requirement.new("< 2.0", ">= 1.0")
p Gem::Requirement.new("= 1.0") == Gem::Requirement.new("= 1.0.0")
p Gem::Requirement.parse(">= 1.2.3").map(&:to_s)
p Gem::Requirement.parse(Gem::Version.new("1.2")).map(&:to_s)
p Gem::Requirement.new(">= 1.0", "< 2.0").requirements.map { |pair| [pair[0], pair[1].to_s] }

# Canonical prerelease comparison and ~> precision preservation
p Gem::Version.new("1.2.0.alpha") <=> Gem::Version.new("1.2.beta")
p Gem::Version.new("1.2.0.alpha.0") <=> Gem::Version.new("1.2.alpha")
p Gem::Requirement.new("~> 1.2.beta").satisfied_by?(Gem::Version.new("1.2.0.alpha"))
p Gem::Requirement.new("~> 1.2", "~> 1.2.0").as_list
p Gem::Requirement.new("~> 1.2", "~> 1.2.0").satisfied_by?(Gem::Version.new("1.5"))
p Gem::Requirement.new("~> 1.2") == Gem::Requirement.new("~> 1.2.0")
p Gem::Requirement.new("~> 1.2.0") == Gem::Requirement.new("~> 1.2.0")
p Gem::Requirement.new("= 1.0", "= 1.0.0").as_list
p Gem::Requirement.new("= 1.0", "= 1.0.0") == Gem::Requirement.new("= 1.0")
p Gem::Requirement.new(">= 1", ">= 1.0", ">= 2") == Gem::Requirement.new(">= 1", ">= 2", ">= 2.0")
p [Gem::Version.new("1.2").eql?(Gem::Version.new("1.2")),
   Gem::Version.new("1.2").hash == Gem::Version.new("1.2").hash,
   { Gem::Version.new("1.2") => :ok }[Gem::Version.new("1.2")],
   [Gem::Version.new("1.2"), Gem::Version.new("1.2"), Gem::Version.new("1.2.0")].uniq.size]

# Factory arity, fallback, nested arrays, and hyphenated prereleases
p Gem::Requirement.create.as_list
p Gem::Requirement.create(">= 1.0", "< 2.0").as_list
p Gem::Requirement.create(Gem::Requirement.new(">= 1.0"), "< 2.0").as_list
p Gem::Requirement.create(false).as_list
p Gem::Requirement.create(123).as_list
p Gem::Requirement.new([[">= 1.0"], [nil, ["< 2.0"]]]).as_list
p Gem::Requirement.create([[">= 1.0"], "< 2.0"]).as_list
p Gem::Version.new("1.0-alpha").to_s
p Gem::Version.new("1.0-a-").to_s
p Gem::Version.new("1.0-a-") < Gem::Version.new("1.0-a")
p Gem::Version.correct?("1.0-alpha")
p Gem::Version.correct?("1.0-a-")
p Gem::Version.correct?("1.0-")
p Gem::Requirement.parse(1).map(&:to_s)
p Gem::Requirement.new(1).as_list
p Gem::Requirement.new(">=0", ">= 0").as_list
p Gem::Requirement.new(">=0", ">= 0").none?
p Gem::Requirement.new(">= 0", ">= 0").none?
p Gem::Requirement.new(">= 1.0-alpha").as_list
p Gem::Requirement.new(">= 1.0-alpha").satisfied_by?(Gem::Version.new("1.0-beta"))
p Gem::Requirement.create(">= 1.0-alpha").as_list
p Gem::Requirement.parse(">= 1.0-alpha.1").map(&:to_s)

begin
  Gem::Requirement.new(">= 1.0-")
rescue Gem::Requirement::BadRequirementError => e
  p [:bad_hyphen, e.is_a?(ArgumentError)]
end

begin
  Gem::Requirement.create("not a version")
rescue Gem::Requirement::BadRequirementError => e
  p [:create_bad, e.is_a?(ArgumentError)]
end

begin
  Gem::Requirement.new("not a version")
rescue Gem::Requirement::BadRequirementError => e
  p [e.is_a?(ArgumentError), e.message]
end

begin
  Gem::Requirement.new("")
rescue Gem::Requirement::BadRequirementError => e
  p [e.is_a?(ArgumentError), e.message]
end

begin
  Gem::Requirement.new(">= 1.0").satisfied_by?("1.0")
rescue ArgumentError => e
  p [e.class, e.message]
end

p Gem::Requirement.new(">= 1") == 3

# hash: order-independent, and a ~> version keeps its precision
def req_hash(*r) = Gem::Requirement.new(*r).hash
p req_hash(">= 1", "< 2") == req_hash("< 2", ">= 1")
p req_hash("= 1.0") == req_hash("= 1"), req_hash("~> 1.0") == req_hash("~> 1.0.0")
p Gem::Version.new("0").canonical_segments, Gem::Version.new("0.0").canonical_segments, Gem::Version.new("0.0.a").canonical_segments
p Gem::Version.new("1.0").hash == Gem::Version.new("1").hash, Gem::Version.new("1.0").eql?(Gem::Version.new("1"))
p Gem::Version.new("0") == Gem::Version.new("0.0")
