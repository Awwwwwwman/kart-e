# Contributing to KART-E

We love your input! We want to make contributing to KART-E as easy and transparent as possible. Our community is built on collaboration.

## Code of Conduct

Participate in a respectful, inclusive, and welcoming environment. Any inappropriate behavior will not be tolerated.

## How Can I Contribute?

### Reporting Bugs

Before submitting a bug report, please check the issue list as you might find out that you don't need to create one. When you are creating a bug report, please include as many details as possible:

- **Use a clear and descriptive title**
- **Describe the exact steps which reproduce the problem**
- **Provide specific examples to demonstrate the steps**
- **Describe the behavior you observed after following the steps**
- **Explain which behavior you expected to see instead and why**
- **Include hardware specifications and software versions**

### Suggesting Enhancements

Enhancement suggestions are tracked as GitHub issues. When creating an enhancement suggestion, please include:

- **Use a clear and descriptive title**
- **Provide a step-by-step description of the suggested enhancement**
- **Provide specific examples to demonstrate the steps**
- **Describe the current behavior and expected behavior**
- **Explain why this enhancement would be useful**

### Pull Requests

- Follow the [style guides](#style-guides)
- Include appropriate test cases
- Update documentation as needed
- Include a clear description of what changes you made

## Style Guides

### Arduino/C++ Code

- Use clear variable names
- Comment complex logic
- Follow Arduino naming conventions
- Test on actual hardware when possible
- Include both motor and system level considerations

### JavaScript/React Code

- Use ES6+ syntax
- Follow Airbnb style guide
- Use meaningful component names
- Include PropTypes or TypeScript annotations
- Keep components focused and reusable

### Firmware Comments

Document:
- Pin configurations and hardware connections
- BLE service and characteristic UUIDs
- Control loop timing and parameters
- Safety features and error handling

### Web Interface Comments

Document:
- Component purpose and props
- API communication methods
- State management logic
- User interaction flows

### Git Commits

- Use clear, descriptive commit messages
- Reference issues where applicable: "Fixes #123"
- Keep commits focused on single changes

## Development Workflow

1. Fork the repository
2. Create a feature branch (`git checkout -b feature/AmazingFeature`)
3. Commit your changes (`git commit -m 'Add AmazingFeature'`)
4. Push to the branch (`git push origin feature/AmazingFeature`)
5. Open a Pull Request

## Testing Guidelines

### Embedded Systems Testing

- Test motor control on physical hardware
- Validate PID parameters in real conditions
- Test BLE communication reliability
- Verify encoder accuracy
- Test safety features (emergency stop)

### Web Interface Testing

```bash
npm test                 # Run jest tests
npm run build           # Verify production build
npm run preview         # Preview production build
```

- Test on multiple browsers
- Verify mobile responsiveness
- Test BLE connectivity
- Validate command sending and telemetry reception

## Documentation

When submitting code, please update relevant documentation:

- Update README.md if adding new features
- Add comments for complex algorithms
- Update hardware requirements if needed
- Document new BLE commands
- Add examples for new functionality

## Development Setup

### ESP32 Development
- Arduino IDE 2.0+ or PlatformIO
- ESP32 board support package
- Appropriate serial drivers for your OS

### Web Development
- Node.js 16+
- npm or yarn
- Modern code editor (VS Code recommended)

## Questions?

Feel free to reach out! We're here to help.

## License

By contributing, you agree that your contributions will be licensed under the same MIT License.

---

Thank you for contributing to KART-E! Your efforts help make this project better for everyone.
