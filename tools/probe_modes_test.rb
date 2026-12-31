require "minitest/autorun"
require_relative "probe_common"

class ProbeModesTest < Minitest::Test
  Case = Struct.new(:id)

  def program(cases) = cases.map { |c| "puts '#{c.id} reference'" }.join("\n")
  def flags(cases) = []

  def setup
    @dir = Dir.mktmpdir("probe modes ")
    @compiler = File.join(@dir, "compiler")
    @cases = [Case.new(1), Case.new(2)]
  end

  def teardown
    FileUtils.remove_entry(@dir)
  end

  def run_probe(modes, source)
    File.write(@compiler, <<~RUBY)
      #!/usr/bin/env ruby
      path = ARGV.fetch(ARGV.index("-o") + 1)
      decisions = ARGV.find { |a| a.start_with?("--decisions=") }
      abort if decisions && !File.empty?(decisions.split("=", 2).last)
      File.write(path, "#!/usr/bin/env ruby\\n" + #{source.inspect})
      File.chmod(0755, path)
    RUBY
    File.chmod(0755, @compiler)
    @probe = ProbeCommon::Probe.new(self, @compiler, RbConfig.ruby, 5, @dir, [], /\A\z/, false, true, modes)
    @probe.spinel(@cases)
  end

  def test_changed_case
    result = run_probe(["gcstress"], <<~'RUBY')
      puts "1 same"
      puts ENV["SPINEL_GC_STRESS"] == "2" ? "2 stress" : "2 plain"
    RUBY
    assert_equal "mode-diff", result.label
    assert_equal [@cases.last], result.at
    assert_equal ["stress"], result.shown[2]
    assert_equal ["plain"], result.plain[2]
  end

  def test_collector_report
    result = run_probe(["gcgen"], <<~'RUBY')
      warn "GC generational check: 1 young object(s)" if ENV["SPINEL_GC_VERIFY_GEN"]
    RUBY
    assert_equal "gc-barrier", result.label
  end

  def test_plain_and_mode_differences
    run_probe(["gcstress"], <<~'RUBY')
      puts ENV["SPINEL_GC_VERIFY"] ? "1 stress" : "1 plain"
    RUBY
    findings = @probe.check(@cases.take(1), { 1 => ["reference"] })
    assert_equal %w[mode-diff output-diff], findings.map(&:label)
    assert_equal [["stress"], ["plain"]], findings.map(&:got)
  end

  def test_root_report
    result = run_probe(["gcstress"], <<~'RUBY')
      warn "*** SPINEL_GC_VERIFY: invalid object ***" if ENV["SPINEL_GC_VERIFY"]
    RUBY
    assert_equal "gc-root", result.label
  end

  def test_rebuilds
    result = run_probe(%w[nodecide O0], 'puts "1 same"')
    assert_equal "ran", result.label
    assert_equal 3, Dir[File.join(@dir, "*.build")].size
    assert_empty Dir[File.join(@dir, "*.bin")]
  end
end
