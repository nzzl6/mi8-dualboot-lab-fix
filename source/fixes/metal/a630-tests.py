from pathlib import Path

def edit(name, old, new):
    path = Path(name)
    text = path.read_text()
    assert old in text, old
    path.write_text(text.replace(old, new))

for file in ['include/hakios-metal/fake_gpu.hpp','tests/command_test.cpp','tests/c_api_test.cpp']:
    edit(file,'0x06030500','0x06030001')
edit('tests/a6xx_test.cpp','127u','64u')
edit('tests/a6xx_test.cpp','kFibersPerSp, 4096u','kFibersPerSp, 2048u')
edit('tests/a6xx_test.cpp','512 * kFibersPerSp), 512u','512 * kFibersPerSp), 256u')
edit('tests/compute_test.cpp','512u * 4096u','512u * 2048u')
edit('src/fake_gpu.cpp','reg(REG_A6XX_HLSQ_CS_CNTL_0) != reg(REG_A6XX_SP_CS_CNTL_0) || reg(REG_A6XX_HLSQ_CS_CNTL_1) != reg(REG_A6XX_SP_CS_CNTL_1)','reg(REG_A6XX_SP_CS_CNTL_0) || reg(REG_A6XX_SP_CS_CNTL_1)')
edit('src/fake_gpu.cpp',"the HLSQ's and the SP's copies of the id registers (CS_CNTL_0, CS_CNTL_1) differ","unexpected LPAC copies of the id registers")
edit('tests/compute_test.cpp','the_fake_refuses_id_registers_whose_two_copies_differ','the_fake_refuses_lpac_registers_on_a630')
edit('tests/compute_test.cpp','h.reg == a6xx::REG_A6XX_SP_CS_CNTL_0','h.reg == a6xx::REG_A6XX_HLSQ_CS_CNTL_0')
edit('tests/compute_test.cpp','words[i + 1] ^= a6xx::A6XX_SP_CS_CNTL_0_LOCALIDREGID(0x4);','words[i] = pm4::type4(a6xx::REG_A6XX_SP_CS_CNTL_0, h.count);')

edit('src/fake_gpu.cpp','reg(REG_A6XX_SP_CS_CTRL_REG1) != reg(REG_A6XX_HLSQ_CS_CTRL_REG1)','reg(REG_A6XX_HLSQ_CS_CTRL_REG1) != 0')
edit('tests/compute_test.cpp','CHECK_EQ(sharedField(big.stream.words()[big.findReg(REG_A6XX_HLSQ_CS_CTRL_REG1)]), 7u);','CHECK_EQ(big.findReg(REG_A6XX_HLSQ_CS_CTRL_REG1), size_t(-1));')
edit('tests/render_test.cpp','512u * 4096u','512u * 2048u')
edit('tests/render_test.cpp','CP_LOAD_STATE6_0_NUM_UNIT__SHIFT, 127u','CP_LOAD_STATE6_0_NUM_UNIT__SHIFT, 64u')
# chain160 exceeds the A630 preload limit, so both guard labels are required.
edit('tests/compute_test.cpp','CHECK(e.findReg(a6xx::REG_A6XX_SP_FS_INSTRLEN) == size_t(-1));','CHECK(e.findReg(a6xx::REG_A6XX_SP_FS_INSTRLEN) != size_t(-1));')
edit('tests/compute_test.cpp','CHECK_EQ(before + after, size_t(0));','CHECK_EQ(before, size_t(1)); CHECK_EQ(after, size_t(1));')
