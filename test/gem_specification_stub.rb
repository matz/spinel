# Gem::Specification empty-registry support: standalone compiled programs that
# require "rubygems" and inspect Gem.loaded_specs or Gem::Specification (for
# example walking specs for gem_dir/full_gem_path/name/version/require_paths)
# compile and match CRuby for absent gems.
require "rubygems"

p Gem.loaded_specs.is_a?(Hash)
p Gem.loaded_specs["spinel-nonexistent-gem"]
p Gem.loaded_specs["spinel-nonexistent-gem"]&.gem_dir
spec = Gem.loaded_specs["spinel-nonexistent-gem"]
p(spec ? spec.full_gem_path : nil)

p Gem::Specification.all.is_a?(Array)
p Gem::Specification.all_names.is_a?(Array)
p Gem::Specification.dirs.is_a?(Array)
p Gem::Specification.each.is_a?(Enumerator)
p Gem::Specification.latest_specs.is_a?(Array)
p Gem::Specification.latest_specs(true).is_a?(Array)
p Gem::Specification.latest_specs(false).is_a?(Array)
p Gem::Specification.latest_specs(true).map { |s| s.require_paths.map { |rp| File.join(s.full_gem_path, rp) } }.flatten.is_a?(Array)
p Gem::Specification.latest_spec_for("spinel-nonexistent-gem")
p Gem::Specification.stubs.is_a?(Array)
p Gem::Specification.stubs_for("spinel-nonexistent-gem")

found = []
ret = Gem::Specification.each do |s|
  if s.name == "spinel-nonexistent-gem" && s.version
    found << File.join(s.gem_dir, "config")
    found << File.join(s.full_gem_path, s.require_paths.first.to_s)
  end
end
p [ret.is_a?(Array), found]

p Gem::Specification.find_all_by_name("spinel-nonexistent-gem")
p Gem::Specification.find_all_by_name("spinel-nonexistent-gem", ">= 0")
p Gem::Specification.find_all_by_name("spinel-nonexistent-gem").map(&:gem_dir)
p Gem::Specification.find_by_path("spinel/nonexistent/path")
p Gem::Specification.select { |s| s.name == "spinel-nonexistent-gem" }
p Gem::Specification.find { |s| s.name == "spinel-nonexistent-gem" }

begin
  Gem::Specification.find_by_name("spinel-nonexistent-gem")
  p :unexpected
rescue Gem::MissingSpecError => e
  p [e.is_a?(Gem::MissingSpecError), e.is_a?(Gem::LoadError), e.is_a?(LoadError),
     e.message.include?("Could not find 'spinel-nonexistent-gem'")]
end

begin
  Gem::Specification.find_by_name("spinel-nonexistent-gem", ">= 1.0")
  p :unexpected
rescue Gem::LoadError => e
  p [e.is_a?(Gem::MissingSpecError), e.message.include?("Could not find 'spinel-nonexistent-gem'")]
end
