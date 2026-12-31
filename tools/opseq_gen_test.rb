require "minitest/autorun"
require "open3"
require_relative "opseq_gen"

class OpSeqGenTest < Minitest::Test
  def setup
    OpSeqGen.load_kinds
  end

  def test_seed_reproduces_a_valid_program
    OpSeqGen::KINDS.each_value do |kind|
      first = OpSeqGen.generate(kind, 9, 12)
      assert OpSeqGen.valid?(first), kind.name
      assert_equal 12, first.steps.size
      assert_equal first, OpSeqGen.generate(kind, 9, 12)
    end
  end

  def test_holders_preserve_results
    kind = OpSeqGen::KINDS.fetch("array_int")
    cases = OpSeqGen::HOLDERS.map.with_index do |holder, i|
      OpSeqGen.generate(kind, 17, 8, holder: holder, id: i + 1)
    end
    out, err, status = Open3.capture3(RbConfig.ruby, "--enable-frozen-string-literal", stdin_data: OpSeqGen.program(cases))
    assert status.success?, err
    results = out.scan(/^#\d+\n(.*?)^#\d+ end$/m).flatten
    assert_equal cases.size, results.size
    assert_equal 1, results.map { |s| s.gsub(/^#\d+\./, "#.") }.uniq.size
    assert_equal 8, results.first.scan(/^#\d+\./).size
  end

  def test_placeholders
    assert_equal 'a.push("A", :B, b)', OpSeqGen.subst('A.push("A", :B, B)', "a", "b")
  end

  def test_invalid_options
    [%w[--cases -1], %w[--ops], %w[--ops bad], %w[--holder bad]].each do |opts|
      capture_io { assert_equal 4, OpSeqGen.main(%w[--kind array_int] + opts) }
    end
  end
end
