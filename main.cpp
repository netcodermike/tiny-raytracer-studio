#include <QtWidgets>
#include <QTemporaryDir>
#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>

struct Vector {
    double x, y, z;
    Vector operator+(Vector other) const { return {x + other.x, y + other.y, z + other.z}; }
    Vector operator-(Vector other) const { return {x - other.x, y - other.y, z - other.z}; }
    Vector operator*(double scale) const { return {x * scale, y * scale, z * scale}; }
};

double dot(Vector a, Vector b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vector normalized(Vector value) { return value * (1 / std::sqrt(dot(value, value))); }

struct Sphere {
    Vector center;
    double radius;
    Vector color;
};

constexpr std::array<Sphere, 3> scene{{
    {{-1, 0, 4}, 1, {.2, .8, .6}},
    {{1, 0, 5}, 1, {.8, .3, .4}},
    {{0, -1001, 4}, 1000, {.65, .65, .7}}
}};

double intersectSphere(Vector origin, Vector direction, const Sphere &sphere)
{
    const auto offset = origin - sphere.center;
    const double b = dot(offset, direction);
    const double discriminant = b * b - dot(offset, offset) + sphere.radius * sphere.radius;
    if (discriminant < 0)
        return -1;
    const double root = std::sqrt(discriminant);
    const double near = -b - root;
    const double far = -b + root;
    if (near > .001)
        return near;
    return far > .001 ? far : -1;
}

double parseLightX(const QString &text)
{
    if (text.trimmed().isEmpty())
        return 2;
    bool ok;
    const double x = text.toDouble(&ok);
    if (!ok || !std::isfinite(x) || std::abs(x) > 5)
        throw std::runtime_error("Light x must be between -5 and 5.");
    return x;
}

Vector trace(double x, double y, Vector light)
{
    constexpr Vector origin{0, .5, -3};
    const Vector ray = normalized({(x - 320) / 400, (200 - y) / 400, 1});
    double nearest = 1e10;
    const Sphere *hit = nullptr;
    for (const auto &sphere : scene) {
        const double distance = intersectSphere(origin, ray, sphere);
        if (distance > 0 && distance < nearest) {
            nearest = distance;
            hit = &sphere;
        }
    }
    if (!hit)
        return {.08, .14, .23};

    const Vector point = origin + ray * nearest;
    const Vector normal = normalized(point - hit->center);
    const Vector shadowOrigin = point + normal * .003;
    const Vector toLight = light - shadowOrigin;
    const double lightDistance = std::sqrt(dot(toLight, toLight));
    const Vector lightDirection = toLight * (1 / lightDistance);
    for (const auto &sphere : scene) {
        const double distance = intersectSphere(shadowOrigin, lightDirection, sphere);
        if (distance > 0 && distance < lightDistance)
            return hit->color * .15;
    }

    const double diffuse = std::max(0., dot(normal, lightDirection));
    const Vector halfway = lightDirection - ray;
    const double specular = diffuse > 0 && dot(halfway, halfway) > 1e-16
        ? std::pow(std::max(0., dot(normal, normalized(halfway))), 32) : 0;
    return hit->color * (.15 + .8 * diffuse) + Vector{1, 1, 1} * (.4 * specular);
}

QImage renderScene(double lightX, bool antialias)
{
    QImage image(640, 400, QImage::Format_RGB32);
    const Vector light{lightX, 4, -1};
    for (int y = 0; y < image.height(); ++y) {
        auto *row = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const Vector color = antialias
                ? (trace(x + .25, y + .25, light) + trace(x + .75, y + .25, light) +
                   trace(x + .25, y + .75, light) + trace(x + .75, y + .75, light)) * .25
                : trace(x + .5, y + .5, light);
            row[x] = QColor::fromRgbF(std::clamp(color.x, 0., 1.), std::clamp(color.y, 0., 1.),
                                      std::clamp(color.z, 0., 1.)).rgb();
        }
    }
    return image;
}

bool selfTest()
{
    const Sphere target{{0, 0, 5}, 1, {}};
    if (intersectSphere({0, 0, 0}, {0, 0, 1}, target) != 4 ||
        intersectSphere({0, 0, 5}, {0, 0, 1}, target) != 1 ||
        intersectSphere({0, 0, 0}, {0, 1, 0}, target) >= 0)
        return false;
    try {
        parseLightX("6");
        return false;
    } catch (const std::runtime_error &) {
    }
    const auto single = renderScene(2, false);
    const auto smooth = renderScene(2, true);
    if (single.size() != QSize(640, 400) || single.pixel(320, 300) == single.pixel(0, 0) ||
        single == renderScene(-3, false) || single == smooth)
        return false;
    QTemporaryDir temporary;
    const auto path = temporary.filePath("render.png");
    return temporary.isValid() && smooth.save(path, "PNG") && QImage(path) == smooth;
}

int main(int argc, char **argv)
{
    if (argc == 2 && QString(argv[1]) == "--self-test") {
        QCoreApplication app(argc, argv);
        return selfTest() ? 0 : 1;
    }

    QApplication app(argc, argv);
    QWidget window;
    window.setWindowTitle("Tiny Raytracer Studio");
    window.resize(780, 540);
    auto layout = new QVBoxLayout(&window);
    layout->addWidget(new QLabel("Two spheres above a curved ground surface, lit by one movable light."));
    auto controls = new QHBoxLayout;
    auto label = new QLabel("&Light x");
    auto input = new QLineEdit("2");
    label->setBuddy(input);
    input->setPlaceholderText("-5 to 5");
    controls->addWidget(label);
    controls->addWidget(input, 1);
    auto antialias = new QCheckBox("Smooth edges (4 samples)");
    controls->addWidget(antialias);
    auto render = new QPushButton("&Render");
    controls->addWidget(render);
    auto save = new QPushButton("Export &PNG");
    controls->addWidget(save);
    layout->addLayout(controls);
    auto preview = new QLabel;
    preview->setAlignment(Qt::AlignCenter);
    layout->addWidget(preview, 1);

    QImage image;
    const auto updateImage = [&] {
        try {
            image = renderScene(parseLightX(input->text()), antialias->isChecked());
            preview->setPixmap(QPixmap::fromImage(image));
        } catch (const std::exception &error) {
            QMessageBox::warning(&window, "Input", error.what());
        }
    };
    QObject::connect(render, &QPushButton::clicked, updateImage);
    QObject::connect(input, &QLineEdit::returnPressed, updateImage);
    QObject::connect(save, &QPushButton::clicked, [&] {
        const auto path = QFileDialog::getSaveFileName(&window, "Export image", {}, "PNG (*.png)");
        if (!path.isEmpty() && !image.save(path, "PNG"))
            QMessageBox::warning(&window, "Export", "Could not write PNG.");
    });
    updateImage();
    window.show();
    return app.exec();
}
