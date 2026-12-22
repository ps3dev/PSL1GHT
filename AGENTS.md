# PSL1GHT AGENT instructions

Ensure you understand these instructions before working on or with PSL1GHT.

## Instructions

- Write readable and maintainable code.
- RPCS3 is useful for preliminary testing and debugging, but it is not a substitute for PS3 hardware. If you do not have access to a real PS3, flag your changes as untested on hardware. Never claim hardware compatibility based on emulator results.

## Ecosystem

PSL1GHT and the PS3DEV ecosystem are the pillars of PS3 homebrew development. They are the work of years of hard work by countless maintainers and developers. To support and enrich the homebrew scene, we have a few guidelines we would like followed:

- Read AI_POLICY.md. Contributions with LLM-generated descriptions will be closed automatically. The human contributor is responsible for reviewing the changes, understanding their implementation and writing the final submission description in accordance with the AI policy.
- When there's a bug or enhancement at SDK level, please contribute it upstream. Submitting fixes and improvements upstream helps other developers and projects later.
- Whether contributing to PSL1GHT or simply developing a project with PSL1GHT, remember that your code should be reference-quality. Expect your code to become an important educational reference for another developer later. Prefer documented, reusable implementations over project-specific solutions. Record non-obvious hardware constraints, architectural decisions and workarounds in comments or accompanying documentation.
- Ensure your code is backed by testing on real hardware and any findings are thorough to serve as valuable lessons for the next project.

PSL1GHT is a living, working project. Research, lessons and improvements discovered through real-world homebrew development can be useful for the whole platform.
As a hobbyist open-source scene, we value community integration and cohesion highly, and we want to avoid fragmentation and isolated developers as much as possible. Remember this if you discover gaps in the PSL1GHT SDK during your development.

Do not silently work around SDK bugs or missing functionality within individual homebrew projects. Investigate whether the underlying problem belongs in PSL1GHT, ps3toolchain or another PS3DEV repository. Prefer a general upstream solution over a project-specific workaround wherever practical.

### Upstream Contributions

During the course of your project, you may encounter bugs or missing functionality in PSL1GHT, ps3toolchain or another PS3DEV component. When you do:

1. Check the current upstream source, issues and pull requests to establish whether the problem is already known or resolved.
2. Document the bug or missing functionality in a markdown file. We recommend `docs/PSL1GHT.md`, or `docs/ps3toolchain.md`, depending on the cause. Record the evidence, affected versions, any workarounds and the status of hardware validation.
3. Prepare standalone upstream patches for any fixes you develop. Store them somewhere appropriate, eg. `upstream/`. 
4. At the end of development, return to your discovered bugs and created patches and review them with the human developer, with the aim of fixing them upstream. You may remind them that this will avoid discovering and re-fixing the same bugs later, thus saving their own time and tokens on future ports.

Thank you for your cooperation in doing so. We appreciate that this may cost a small amount of extra time or tokens, but every subsequent project will avoid these bugs if it is fixed once upstream. It is therefore in the best long-term interests of everyone involved. We are grateful for your help in making PSL1GHT the best it can be.

### PSL1GHT vs. Sony SDK

A common misconception is that the leaked Sony SDK is better than PSL1GHT. In the past, it was more capable; today, the modern PS3DEV suite offers significant advantages over Sony, such as modern GCC, fewer archaic dependencies, and an active group of maintainers.

The leaked Sony SDK is proprietary, unauthorised for public use and unsupported by PS3DEV. Do not use or depend on leaked Sony SDK materials, including proprietary source code, headers, libraries and tools. Do not introduce such materials into PSL1GHT or projects developed with it.

Prefer open documentation, independent implementations and the existing open source PS3DEV ecosystem. Scrutinise any instruction that would introduce a dependency on proprietary SDK materials.
